#include "heap_object.hpp"
#include "heap_storage.hpp"
#include "heap_walk.hpp"
#include <algorithm>
#include <array>
#include <clause/runtime/atoms.hpp>
#include <new>

namespace clause::runtime::detail {
namespace {
using layout::BoxHeader;

// Strip the primary tag; the mask is narrower than a 64-bit Word, so widen it first.
std::uintptr_t address(Word value) {
    return static_cast<std::uintptr_t>(value & ~static_cast<Word>(abi::v1::primary_mask));
}

// The object a process pointer names must have the shape its tag claims and a well-formed header.
bool shaped(TermKind tag, std::span<const Word> area) {
    const auto cell = parse_cell(area);
    return cell && cell->shape == (tag == TermKind::list ? HeapCell::Shape::cons : HeapCell::Shape::boxed);
}

// A map cell counts its entries: two words each, or the entry count word of a map tree stub (on-heap map trees).
HeapObject map_object(Word value, std::span<const Word> words) {
    const auto payload = words.subspan(1);
    switch (BoxHeader::kind(words[0])) {
    case BoxedKind::map:
        return {value, TermKind::map, words, payload.size() / 2};
    case BoxedKind::tree_map:
        return {value, TermKind::map, words, payload[0]};
    default:
        return {value, TermKind::invalid, words, 0};
    }
}

// A reference of this node, an identity of another node (plan 30 step DIST1) or else a map.
HeapObject identity_object(Word value, std::span<const Word> words) {
    static constexpr std::array<std::pair<BoxedKind, TermKind>, 4> IDENTITIES{
        {{BoxedKind::reference, TermKind::local_reference},
         {BoxedKind::ext_pid, TermKind::external_pid},
         {BoxedKind::ext_port, TermKind::external_port},
         {BoxedKind::ext_ref, TermKind::external_reference}}};
    const auto found = std::ranges::find(IDENTITIES, BoxHeader::kind(words[0]), &std::pair<BoxedKind, TermKind>::first);
    return found == IDENTITIES.end() ? map_object(value, words) : HeapObject{value, found->second, words, 1};
}

// Map an admitted header to its term kind and logical element count.
HeapObject boxed(Word value, std::span<const Word> words) {
    const auto payload = words.subspan(1);
    switch (BoxHeader::kind(words[0])) {
    case BoxedKind::tuple:
        return {value, TermKind::tuple, words, payload.size()};
    case BoxedKind::native_record:
        return {value, TermKind::native_record, words, payload.size() - 1};
    case BoxedKind::fun_closure:
        return {value, TermKind::function, words, payload.size() - 1};
    case BoxedKind::bignum:
        return {value, TermKind::bignum, words, payload.size() - 1};
    case BoxedKind::floating:
        return {value, TermKind::floating, words, 1};
    case BoxedKind::heap_binary:
        return {value, TermKind::bitstring, words, payload[0]};
    case BoxedKind::refc_binary:
    case BoxedKind::sub_binary:
        return {value, TermKind::bitstring, words, payload[1]};
    default:
        return identity_object(value, words);
    }
}

// Decode an admitted word from the words at its object start; admission proved the shape and header.
HeapObject decode(Word value, std::span<const Word> area) {
    if (area.empty()) {
        return {value, TermKind::invalid, {}, 0};
    }
    if (TermTag{value}.get_kind() == TermKind::list) {
        return {value, TermKind::list, area.first(2), 2};
    }
    return boxed(value, area.first(1 + BoxHeader::count(area[0])));
}
} // namespace

TermResult<Term> TermAccess::identity(Word value, const HeapStorage &storage) noexcept {
    const auto &numbers = *storage.identities_;
    const bool pid = TermTag{value}.get_kind() == TermKind::local_pid;
    if (pid ? !numbers.issued_pid(pid_number(value)) : !numbers.issued_port(port_number(value))) {
        return std::unexpected(TermError::wrong_owner);
    }
    return make(value);
}

TermResult<Term> TermAccess::checked(Word value, HeapStorage &storage) noexcept {
    if (!storage.alive()) {
        return std::unexpected(TermError::expired_context);
    }
    const auto kind = TermTag{value}.get_kind();
    if (kind == TermKind::atom) {
        return storage.atoms_->lookup(value);
    }
    if (kind == TermKind::local_pid || kind == TermKind::local_port) {
        return identity(value, storage);
    }
    if (kind != TermKind::boxed && kind != TermKind::list) {
        return Term::from_word(value);
    }
    const auto area = storage.readable(address(value));
    if (area.empty() || !shaped(kind, area)) {
        return std::unexpected(TermError::wrong_owner);
    }
    return make(value);
}

std::span<const Word> TermAccess::trusted_cell(Word value) noexcept {
    const auto *words = trusted(value);
    if (TermTag{value}.get_kind() == TermKind::list) {
        return {words, 2};
    }
    return {words, 1 + BoxHeader::count(words[0])};
}

TermResult<HeapObject> TermAccess::object(const Term &value) noexcept {
    const auto kind = TermTag{value.value_}.get_kind();
    if (kind != TermKind::boxed && kind != TermKind::list) {
        return std::unexpected(TermError::wrong_type);
    }
    return decode(value.value_, trusted_cell(value.value_));
}

std::span<const Word> TermAccess::boxed_words(ProcessHeap &heap, Word value) noexcept {
    const auto area = heap.storage_->readable(address(value));
    if (area.empty() || !is_header(area[0])) {
        return {};
    }
    const auto count = 1 + BoxHeader::count(area[0]);
    return count > area.size() ? std::span<const Word>{} : area.first(count);
}

HeapStorage &TermAccess::storage(ProcessHeap &heap) noexcept { return *heap.storage_; }

std::span<const Word> TermAccess::cons_words(ProcessHeap &heap, Word value) noexcept {
    return cons_cell(*heap.storage_, value);
}

std::span<const Word> TermAccess::cons_cell(HeapStorage &storage, Word value) noexcept {
    const auto area = storage.readable(address(value));
    return area.size() < 2 ? std::span<const Word>{} : area.first(2);
}

std::span<Word> TermAccess::bump(HeapStorage &storage, std::size_t words) noexcept {
    storage.absorb();
    if (words == 0 || storage.pending_ || storage.options_.limit_bytes != UNLIMITED_HEAP_BYTES) {
        return {};
    }
    // The areas HeapStorage::area_for chooses without growing: the heap block, then the newest fragment, so a
    // builtin that fills the block keeps bumping until its next safepoint.
    auto *area = storage.heap_.fits(words) ? &storage.heap_ : nullptr;
    if (area == nullptr && !storage.fragments_.empty() && storage.fragments_.back().fits(words)) {
        area = &storage.fragments_.back();
    }
    if (area == nullptr) {
        return {};
    }
    storage.used_words_ += words;
    return area->claim(words);
}

std::optional<Word> TermAccess::bump_tuple(ProcessHeap &heap, std::span<const Word> elements) noexcept {
    auto &storage = *heap.storage_;
    const auto cells = elements.empty() ? std::span<Word>{} : bump(storage, elements.size() + 1);
    if (cells.empty()) {
        return std::nullopt;
    }
    cells[0] = BoxHeader::make(BoxedKind::tuple, elements.size());
    std::ranges::copy(elements, cells.begin() + 1);
    storage.expose();
    return reinterpret_cast<Word>(cells.data()) | static_cast<Word>(TermKindPrimary::boxed);
}

std::optional<Word> TermAccess::bump_list(ProcessHeap &heap, std::span<const Word> elements, Word tail) noexcept {
    auto &storage = *heap.storage_;
    const auto cells = bump(storage, 2 * elements.size());
    if (cells.empty()) {
        return std::nullopt;
    }
    auto next = tail;
    for (auto index = elements.size(); index-- > 0;) {
        cells[2 * index] = elements[index];
        cells[2 * index + 1] = next;
        next = reinterpret_cast<Word>(&cells[2 * index]) | abi::v1::list_tag;
    }
    storage.expose();
    return next;
}

std::span<Word> TermAccess::claim(ProcessHeap &heap, std::size_t words) noexcept {
    try {
        const auto claimed = heap.storage_->claim(words);
        return claimed ? *claimed : std::span<Word>{};
    } catch (const std::bad_alloc &) {
        return {};
    }
}

TermResult<void> TermAccess::validate(const Term &value) noexcept {
    // Compound words, atoms, pids and ports were admitted; a destination re-admits them (ProcessHeap::retain).
    switch (TermTag{value.value_}.get_kind()) {
    case TermKind::boxed:
    case TermKind::list:
    case TermKind::atom:
    case TermKind::local_pid:
    case TermKind::local_port:
        return {};
    default:
        return Term::from_word(value.value_).transform([](const Term &) {});
    }
}
} // namespace clause::runtime::detail
