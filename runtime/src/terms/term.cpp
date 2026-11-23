#include "../memory/heap_object.hpp"
#include "../memory/heap_storage.hpp"
#include "atom_table.hpp"
#include "term_layout.hpp"
#include <array>
#include <clause/runtime/atoms.hpp>
#include <clause/runtime/process_context.hpp>

namespace clause::runtime {
TermResult<Term> Term::from_word(Word value) noexcept {
    const auto kind = classify_immediate(value);
    if (!kind) {
        return std::unexpected(kind.error());
    }
    if (*kind != TermKind::smallint && *kind != TermKind::empty_tuple && *kind != TermKind::empty_list) {
        return std::unexpected(TermError::not_implemented);
    }
    Term result;
    result.value_ = value;
    return result;
}

TermResult<Term> Term::from_word(Word value, ProcessContext &context) noexcept {
    return detail::TermAccess::admit(value, *context.heap().storage_);
}

void Term::rebind(Word value) noexcept { value_ = value; }

// The record of an atom term, read from the process-wide atom table (one-word terms).
static TermResult<const AtomValue *> atom_record(Word value) noexcept {
    if (TermTag{value}.get_kind() != TermKind::atom) {
        return std::unexpected(TermError::wrong_type);
    }
    const auto *record = detail::atom_table::find(value);
    if (!record) {
        return std::unexpected(TermError::expired_context);
    }
    return record;
}

bool Term::is_atom() const { return TermTag{value_}.get_kind() == TermKind::atom; }

TermResult<AtomId> Term::atom_id() const {
    if (!is_atom()) {
        return std::unexpected(TermError::wrong_type);
    }
    return value_ >> abi::v1::atom_tag_bits;
}

TermResult<std::string> Term::atom_utf8() const {
    return atom_spelling().and_then([](std::string_view spelling) -> TermResult<std::string> {
        try {
            return std::string(spelling);
        } catch (const std::bad_alloc &) {
            return std::unexpected(TermError::resource_limit);
        }
    });
}

TermResult<bool> Term::boolean_value() const {
    if (value_ == abi::v1::true_atom || value_ == abi::v1::false_atom) {
        return value_ == abi::v1::true_atom;
    }
    return std::unexpected(TermError::wrong_type);
}

bool Term::is_boolean() const { return boolean_value().has_value(); }

TermResult<std::string_view> Term::atom_spelling() const noexcept {
    return atom_record(value_).transform([](const AtomValue *record) { return std::string_view{record->spelling}; });
}

Word Term::word() const noexcept { return value_; }

namespace {
// The headers the table below covers: BoxedKind's five bits.
constexpr std::size_t HEADER_KINDS = 32;

// The term kind each boxed header stands for by itself; invalid for a header that is no term of its own. Read by
// Term::kind, which every type test goes through, instead of decoding the whole cell (kind fast path).
constexpr std::array<TermKind, HEADER_KINDS> KIND_OF_HEADER = [] {
    std::array<TermKind, HEADER_KINDS> kinds{};
    kinds.fill(TermKind::invalid);
    const auto set = [&kinds](BoxedKind header, TermKind kind) { kinds.at(static_cast<std::size_t>(header)) = kind; };
    set(BoxedKind::tuple, TermKind::tuple);
    set(BoxedKind::native_record, TermKind::native_record);
    set(BoxedKind::bignum, TermKind::bignum);
    set(BoxedKind::reference, TermKind::local_reference);
    set(BoxedKind::fun_closure, TermKind::function);
    set(BoxedKind::floating, TermKind::floating);
    set(BoxedKind::refc_binary, TermKind::bitstring);
    set(BoxedKind::heap_binary, TermKind::bitstring);
    set(BoxedKind::sub_binary, TermKind::bitstring);
    set(BoxedKind::ext_pid, TermKind::external_pid);
    set(BoxedKind::ext_port, TermKind::external_port);
    set(BoxedKind::ext_ref, TermKind::external_reference);
    set(BoxedKind::map, TermKind::map);
    set(BoxedKind::tree_map, TermKind::map);
    return kinds;
}();
} // namespace

TermKind Term::kind() const {
    const auto kind = TermTag{value_}.get_kind();
    if (kind != TermKind::boxed) {
        // A list word names a cons cell; every other word here is an immediate.
        return kind;
    }
    const auto header = detail::layout::BoxHeader::kind(detail::TermAccess::trusted(value_)[0]);
    return KIND_OF_HEADER.at(static_cast<std::size_t>(header) % HEADER_KINDS);
}

} // namespace clause::runtime
