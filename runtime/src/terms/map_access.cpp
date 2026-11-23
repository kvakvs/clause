#include "../memory/heap_object.hpp"
#include "maps.hpp"
#include "structural_order.hpp"
#include "word_order.hpp"
#include <new>
#include <stdexcept>

namespace clause::runtime::detail {
TermResult<MapPosition> map_position(std::span<const MapEntry> entries, const Term &key) {
    std::size_t first = 0;
    std::size_t last = entries.size();
    while (first < last) {
        const auto middle = first + (last - first) / 2;
        const auto order = structural_order(entries[middle].first, key, true);
        if (!order) {
            return std::unexpected(order.error());
        }
        if (*order == 0) {
            return MapPosition{middle, true};
        }
        if (*order < 0) {
            first = middle + 1;
        } else {
            last = middle;
        }
    }
    return MapPosition{first, false};
}

const layout::TreeMapCell *tree_of(const HeapObject &object) noexcept {
    return layout::BoxHeader::kind(object.words[0]) == BoxedKind::tree_map
               ? reinterpret_cast<const layout::TreeMapCell *>(object.words.data())
               : nullptr;
}

TermResult<int> TermProbe::order(Word stored) const {
    // A stored key of the map's own words needs no admission when the words decide (cheap term access).
    if (stored == key_.word()) {
        return 0;
    }
    if (const auto order = small_order(stored, key_.word())) {
        return *order;
    }
    // Two atoms order by their spellings, read from the atom table with no Term (map atom keys).
    if (const auto order = atom_order(stored, key_.word())) {
        return *order;
    }
    const auto key = TermAccess::child(map_, stored);
    if (!key) {
        return std::unexpected(TermError::invalid_encoding);
    }
    return structural_order(*key, key_, true);
}

TermResult<MapEntry> map_entry(const Term &map, std::size_t index) {
    const auto size = map.map_size();
    if (!size) {
        return std::unexpected(size.error());
    }
    if (index >= *size) {
        return std::unexpected(TermError::out_of_range);
    }
    const auto object = TermAccess::object(map).value();
    const auto *tree = tree_of(object);
    const auto words = tree ? map_tree_at(MapNode::at(tree->root_), index)
                            : MapWords{object.words[1 + 2 * index], object.words[2 + 2 * index]};
    const auto key = TermAccess::child(map, words.first);
    const auto value = TermAccess::child(map, words.second);
    if (!key || !value) {
        return std::unexpected(TermError::invalid_encoding);
    }
    return MapEntry{*key, *value};
}

bool immediate_key(Word key) noexcept {
    const auto primary = key & static_cast<Word>(abi::v1::primary_mask);
    return primary != abi::v1::list_tag && primary != abi::v1::boxed_tag;
}

namespace {
// The value word of an immediate key in a classic map's cell, found by scanning the key words: such a key equals a
// stored key only as the same word, so nothing is ordered (map atom keys).
std::optional<Word> scan(std::span<const Word> pairs, Word key) noexcept {
    for (std::size_t index = 0; index + 1 < pairs.size(); index += 2) {
        if (pairs[index] == key) {
            return pairs[index + 1];
        }
    }
    return std::nullopt;
}

// The value of an immediate key among a classic map's key and value words (map atom keys).
TermResult<std::optional<Term>> find_word(const Term &map, std::span<const Word> pairs, Word key) {
    const auto value = scan(pairs, key);
    if (!value) {
        return std::nullopt;
    }
    return TermAccess::child(map, *value).transform([](const Term &found) { return std::optional<Term>(found); });
}

// Search a map tree (on-heap map trees).
TermResult<std::optional<Term>> find_in_tree(const Term &map, const Term &key, const layout::TreeMapCell &tree) {
    const TermProbe probe({.map = map, .key = key});
    const auto found = map_tree_find(tree.root_, probe);
    if (!found) {
        return std::unexpected(found.error());
    }
    if (!*found) {
        return std::nullopt;
    }
    return TermAccess::child(map, **found).transform([](const Term &value) { return std::optional<Term>(value); });
}

// The value of a key among a classic map's key and value words, by binary search in key order: the stored key
// words are probed and only the found value becomes a term (OPT0.5).
TermResult<std::optional<Term>> find_ordered(const Term &map, const Term &key, std::span<const Word> pairs) {
    const TermProbe probe({.map = map, .key = key});
    std::size_t first = 0;
    std::size_t last = pairs.size() / 2;
    while (first < last) {
        const auto middle = first + (last - first) / 2;
        const auto order = probe.order(pairs[2 * middle]);
        if (!order) {
            return std::unexpected(order.error());
        }
        if (*order == 0) {
            return TermAccess::child(map, pairs[1 + 2 * middle]).transform([](const Term &value) {
                return std::optional<Term>(value);
            });
        }
        if (*order < 0) {
            first = middle + 1;
        } else {
            last = middle;
        }
    }
    return std::nullopt;
}

// Search published storage without materializing an entry vector or coercing key types.
TermResult<std::optional<Term>> find(const Term &map, const Term &key, std::size_t size) {
    const auto admitted = TermAccess::child(map, key.word());
    if (!admitted) {
        return std::unexpected(admitted.error());
    }
    const auto object = TermAccess::object(map).value();
    if (const auto *tree = tree_of(object)) {
        return find_in_tree(map, *admitted, *tree);
    }
    const auto pairs = object.words.subspan(1, 2 * size);
    return immediate_key(key.word()) ? find_word(map, pairs, key.word()) : find_ordered(map, *admitted, pairs);
}
} // namespace
} // namespace clause::runtime::detail

namespace clause::runtime {
bool Term::is_map() const { return kind() == TermKind::map; }

TermResult<std::size_t> Term::map_size() const {
    const auto object = detail::TermAccess::object(*this);
    if (!object) {
        return std::unexpected(object.error());
    }
    if (object->kind != TermKind::map) {
        return std::unexpected(TermError::wrong_type);
    }
    return object->count;
}

TermResult<std::optional<Term>> Term::map_find(const Term &key) const {
    return map_size().and_then([&](std::size_t size) { return detail::find(*this, key, size); });
}

TermResult<bool> Term::map_contains(const Term &key) const {
    return map_find(key).transform([](const auto &value) { return value.has_value(); });
}

TermResult<std::vector<std::pair<Term, Term>>> Term::map_entries() const {
    const auto size = map_size();
    if (!size) {
        return std::unexpected(size.error());
    }
    try {
        detail::MapEntries entries;
        entries.reserve(*size);
        if (const auto *tree = detail::tree_of(detail::TermAccess::object(*this).value())) {
            // An in-order walk instead of one descent per entry (on-heap map trees).
            detail::map_tree_entries(tree->root_, [&](detail::MapWords words) {
                entries.emplace_back(detail::TermAccess::child(*this, words.first).value(),
                                     detail::TermAccess::child(*this, words.second).value());
            });
            return entries;
        }
        for (std::size_t i = 0; i < *size; ++i) {
            entries.push_back(detail::map_entry(*this, i).value());
        }
        return entries;
    } catch (const std::bad_alloc &) {
        return std::unexpected(TermError::out_of_memory);
    } catch (const std::length_error &) {
        return std::unexpected(TermError::resource_limit);
    }
}
} // namespace clause::runtime
