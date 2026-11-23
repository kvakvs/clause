#pragma once
#include "../memory/heap_object.hpp"
#include "map_tree.hpp"
#include <clause/runtime/terms.hpp>

namespace clause::runtime::detail {
using MapEntry = std::pair<Term, Term>;
using MapEntries = std::vector<MapEntry>;

struct MapUpdate {
    // Preserve source update order and distinguish replacement-only entries from associations.
    Term key;
    Term value;
    bool exact;
};

struct MapFault {
    // Keep the offending key/map owned until generated error handling transfers its root.
    TermError error;
    Term payload;
};

using MapResult = std::expected<Term, MapFault>;

struct MapPosition {
    // A lower-bound slot also records equality, avoiding a second potentially expensive key comparison.
    std::size_t index;
    bool found;
};

// Whether a key word holds its whole term: it equals a stored key only as the same word (map atom keys).
bool immediate_key(Word key) noexcept;
// Find the exact-order slot of key by binary search; shared by staged updates and published lookup.
TermResult<MapPosition> map_position(std::span<const MapEntry> entries, const Term &key);
// Read one canonical pair after the owning map's shape and lifetime have been proved.
TermResult<MapEntry> map_entry(const Term &map, std::size_t index);
// The tree stub of an admitted map object, or null for a classic map cell (on-heap map trees).
const layout::TreeMapCell *tree_of(const HeapObject &object) noexcept;

struct ProbeTarget {
    // The map whose heap holds the stored keys, and the admitted key they are ordered against.
    const Term &map;
    const Term &key;
};

// Orders the stored keys of one map's tree against an admitted probe key, in exact order (on-heap map trees).
class TermProbe final : public MapProbe {
  public:
    explicit TermProbe(ProbeTarget target) : map_(target.map), key_(target.key) {}

    TermResult<int> order(Word stored) const override;

  private:
    // The map whose heap holds the stored keys, and the probe key.
    const Term &map_;
    const Term &key_;
};

struct TreeRoot {
    // A map tree's root word, its entries and the edit token that created the root (on-heap map trees).
    Word root;
    std::size_t size;
    std::size_t edit;
};

struct MapAccess {
    // Validate and normalize all associations before publishing a single immutable map.
    static TermResult<Term> make(ProcessHeap &heap, std::span<const MapEntry> entries);
    // Apply updates to a temporary canonical table; failure publishes no partial map. An owned update may change an
    // off-heap source map in place (OPT0.5B).
    static MapResult update(ProcessHeap &heap, const Term &map, std::span<const MapUpdate> updates, bool owned = false);
    // Publish only an already validated canonical table, using stable owner-indexed backing; above
    // MAP_TREE_THRESHOLD entries as a map tree (on-heap map trees).
    static TermResult<Term> publish(ProcessHeap &heap, std::span<const MapEntry> entries);
    // Apply updates to a map tree by path copying; the source map stays unchanged. An owned update (OPT0.5B) takes
    // over the stub's tree and changes the nodes its source's update created in place, leaving the stub consumed.
    static MapResult update_tree(ProcessHeap &heap, const Term &map, layout::TreeMapCell &stub,
                                 std::span<const MapUpdate> updates, bool owned);
    // Build and publish a map tree of sorted, distinct entries (on-heap map trees).
    static TermResult<Term> publish_tree(ProcessHeap &heap, std::span<const MapWords> entries);
    // Publish the stub of a tree.
    static TermResult<Term> publish_stub(ProcessHeap &heap, const TreeRoot &tree);
    // One update of a map tree of this heap at a small-integer key, read and written as words with no Term per
    // argument (word-level map updates); none, with nothing changed, when the words do not decide it (another key
    // kind met, a missing exact key, no memory), and the caller takes the general path. An owned update changes the
    // map in place while no collection ran since its source's update (OPT3.15).
    static std::optional<Word> update_small_key(ProcessHeap &heap, Word map, MapWords entry, bool exact,
                                                bool owned = false);
    // Publish key and value words already in exact key order: a classic map cell, or above MAP_TREE_THRESHOLD
    // entries a map tree (OPT0.5).
    static TermResult<Term> publish_words(ProcessHeap &heap, std::span<const MapWords> entries);
    // The map's key and value words readable by index (MapOperation::entries, OPT0.13): a classic map itself, or a
    // copy of a map tree's entries in a tuple-shaped cell, which may pass the tuple arity limit because Erlang
    // code never sees it.
    static TermResult<Term> entries(ProcessHeap &heap, const Term &map);
};
} // namespace clause::runtime::detail
