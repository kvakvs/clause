#include "../../terms/word_order.hpp"
#include "../portions.hpp"
#include "../typed.hpp"
#include "hashing.hpp"
#include "terms.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

// The process dictionary builtins (plan step 41C, docs/processes.md#process-dictionary): put/2, get/0,1,
// get_keys/0,1 and erase/0,1. Entries are words of the caller's heap, found by exact equality; the order of get/0
// and get_keys/0,1 is unspecified, as in OTP. A dictionary of INDEX_FROM entries or more finds its entries through
// a hash index (process dictionary index), a smaller one by searching them.
namespace clause::runtime::builtins {
namespace {
using Dictionary = ProcessDictionary;
using Entries = std::vector<Dictionary::Entry>;

// Entries from which the index is kept: below it, searching a few words is faster than hashing the key.
constexpr std::size_t INDEX_FROM = 16;
// A free slot of the index.
constexpr auto EMPTY = std::numeric_limits<std::uint32_t>::max();

// Whether a word holds its whole term (no heap cell).
bool immediate(Word word) {
    const auto kind = TermTag{word}.get_kind();
    return kind != TermKind::list && kind != TermKind::boxed;
}

// Whether two words of one process are exactly equal; distinct immediates never are. Cells the word-level order
// reads are compared in place, with no Term (process dictionary index).
bool same(ProcessContext &context, Word left, Word right) {
    if (left == right) {
        return true;
    }
    if (immediate(left) || immediate(right)) {
        return false;
    }
    if (const auto equal = detail::word_exact(context.heap(), left, right)) {
        return *equal;
    }
    const auto term = need(Term::from_word(left, context));
    return need(term.exactly_equal(need(Term::from_word(right, context))));
}

// The index hash of a key: an immediate's own bits, else the term's hash, which no collection changes.
std::uint32_t key_hash(ProcessContext &context, Word key) {
    if (immediate(key)) {
        return static_cast<std::uint32_t>((std::uint64_t{key} * 0x9E3779B97F4A7C15ULL) >> 32U);
    }
    return word_hash(context, key);
}

// Put entry `position` into the first free slot of its probe run.
void place(Dictionary::Index &index, std::uint32_t position) {
    const auto mask = index.slots_.size() - 1;
    auto slot = index.hashes_[position] & mask;
    while (index.slots_[slot] != EMPTY) {
        slot = (slot + 1) & mask;
    }
    index.slots_[slot] = position;
}

// Remake the slots for the hashed entries, a quarter full at most.
void rebuild(Dictionary::Index &index) {
    index.slots_.assign(std::bit_ceil(index.hashes_.size() * 4), EMPTY);
    for (std::uint32_t position = 0; position < index.hashes_.size(); ++position) {
        place(index, position);
    }
}

// The slot that holds entry `position`.
std::size_t slot_of(const Dictionary::Index &index, std::uint32_t position) {
    const auto mask = index.slots_.size() - 1;
    auto slot = index.hashes_[position] & mask;
    while (index.slots_[slot] != position) {
        slot = (slot + 1) & mask;
    }
    return slot;
}

// Free `slot`, moving later entries of its probe run back so that none is cut off from its first slot.
void release(Dictionary::Index &index, std::size_t slot) {
    const auto mask = index.slots_.size() - 1;
    auto hole = slot;
    for (auto next = (hole + 1) & mask; index.slots_[next] != EMPTY; next = (next + 1) & mask) {
        const auto first = index.hashes_[index.slots_[next]] & mask;
        if (((next - first) & mask) >= ((next - hole) & mask)) {
            index.slots_[hole] = index.slots_[next];
            hole = next;
        }
    }
    index.slots_[hole] = EMPTY;
}

// The entry of `key` through the index, or the end of the entries.
Entries::iterator indexed(ProcessContext &context, Dictionary &dictionary, Word key) {
    auto &entries = dictionary.entries();
    const auto &index = dictionary.index();
    const auto hash = key_hash(context, key);
    const auto mask = index.slots_.size() - 1;
    for (auto slot = hash & mask; index.slots_[slot] != EMPTY; slot = (slot + 1) & mask) {
        const auto position = index.slots_[slot];
        if (index.hashes_[position] == hash && same(context, entries[position].key, key)) {
            return entries.begin() + position;
        }
    }
    return entries.end();
}

// The entry of `key`, or the end of the entries.
Entries::iterator find(ProcessContext &context, Dictionary &dictionary, Word key) {
    if (!dictionary.index().slots_.empty()) {
        return indexed(context, dictionary, key);
    }
    return std::ranges::find_if(dictionary.entries(), [&](const auto &entry) { return same(context, entry.key, key); });
}

// Add the entry of a new key; the index starts at INDEX_FROM entries and is remade when half full.
void add(ProcessContext &context, Dictionary &dictionary, Dictionary::Entry entry) {
    auto &entries = dictionary.entries();
    auto &index = dictionary.index();
    entries.push_back(entry);
    if (index.slots_.empty() && entries.size() < INDEX_FROM) {
        return;
    }
    for (auto position = index.hashes_.size(); position < entries.size(); ++position) {
        index.hashes_.push_back(key_hash(context, entries[position].key));
    }
    if (index.hashes_.size() * 2 > index.slots_.size()) {
        rebuild(index);
    } else {
        place(index, static_cast<std::uint32_t>(entries.size() - 1));
    }
}

// Remove the entry at `found`; the last entry takes its place, as the order of get/0 has it.
void remove(Dictionary &dictionary, Entries::iterator found) {
    auto &entries = dictionary.entries();
    auto &index = dictionary.index();
    if (!index.slots_.empty()) {
        const auto position = static_cast<std::uint32_t>(found - entries.begin());
        const auto last = static_cast<std::uint32_t>(entries.size() - 1);
        release(index, slot_of(index, position));
        if (position != last) {
            index.slots_[slot_of(index, last)] = position;
            index.hashes_[position] = index.hashes_[last];
        }
        index.hashes_.pop_back();
    }
    *found = entries.back();
    entries.pop_back();
}

// A list of {Key, Value} tuples of the entries.
TermResult<Term> pairs(ProcessContext &context, const Entries &entries) {
    TermFactory factory(context);
    std::vector<Word> items;
    items.reserve(entries.size());
    for (const auto &entry : entries) {
        const std::array words{entry.key, entry.value};
        items.push_back(need(factory.tuple_words(words)).word());
    }
    return factory.list_words(items, need(factory.nil()));
}

// put(Key, Value): the previous value, or undefined. put/2, get/1 and erase/1 work on the argument and entry words,
// which are this process's terms already, admitting none (cheap dictionary access).
Word put(ProcessContext &context, Arguments arguments) {
    auto &dictionary = context.dictionary();
    const auto found = find(context, dictionary, arguments[0]);
    if (found == dictionary.entries().end()) {
        add(context, dictionary, {arguments[0], arguments[1]});
        return abi::v1::undefined_atom;
    }
    return std::exchange(found->value, arguments[1]);
}

// get(Key): the value, or undefined.
Word get(ProcessContext &context, Arguments arguments) {
    auto &dictionary = context.dictionary();
    const auto found = find(context, dictionary, arguments[0]);
    return found == dictionary.entries().end() ? abi::v1::undefined_atom : found->value;
}

// get(): every {Key, Value}.
TermResult<Term> get_all(ProcessContext &context) { return pairs(context, context.dictionary().entries()); }

// get_keys(): every key.
TermResult<Term> get_keys(ProcessContext &context) {
    const auto &entries = context.dictionary().entries();
    std::vector<Word> keys;
    keys.reserve(entries.size());
    std::ranges::transform(entries, std::back_inserter(keys), &ProcessDictionary::Entry::key);
    TermFactory factory(context);
    return factory.list_words(keys, need(factory.nil()));
}

// get_keys(Value): the keys whose value is exactly Value.
TermResult<Term> get_keys_of(ProcessContext &context, const Term &value) {
    std::vector<Word> keys;
    for (const auto &entry : context.dictionary().entries()) {
        if (same(context, entry.value, value.word())) {
            keys.push_back(entry.key);
        }
    }
    TermFactory factory(context);
    return factory.list_words(keys, need(factory.nil()));
}

// erase(Key): the value it had, or undefined.
Word erase(ProcessContext &context, Arguments arguments) {
    auto &dictionary = context.dictionary();
    const auto found = find(context, dictionary, arguments[0]);
    if (found == dictionary.entries().end()) {
        return abi::v1::undefined_atom;
    }
    const auto previous = found->value;
    remove(dictionary, found);
    return previous;
}

// erase(): every {Key, Value}, leaving the dictionary empty.
TermResult<Term> erase_all(ProcessContext &context) {
    auto &entries = context.dictionary().entries();
    auto result = pairs(context, entries);
    if (result) {
        entries.clear();
        context.dictionary().index() = {};
    }
    return result;
}

constexpr std::array DICTIONARY_BUILTINS{
    BuiltinEntry{"erlang", "put", 2, &guarded<put>}, BuiltinEntry{"erlang", "get", 1, &guarded<get>},
    typed_entry<get_all>("erlang", "get"),           typed_entry<get_keys>("erlang", "get_keys"),
    typed_entry<get_keys_of>("erlang", "get_keys"),  BuiltinEntry{"erlang", "erase", 1, &guarded<erase>},
    typed_entry<erase_all>("erlang", "erase"),
};
} // namespace
} // namespace clause::runtime::builtins

namespace clause::runtime {
std::span<const BuiltinEntry> dictionary_builtins() noexcept { return builtins::DICTIONARY_BUILTINS; }
} // namespace clause::runtime
