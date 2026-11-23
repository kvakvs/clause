#pragma once

// The process dictionary (plan step 41C, docs/processes.md#process-dictionary): key/value words of the owner's
// heap, collection roots until erased or the process ends. Lookup by exact equality lives with the builtins.
#include "terms.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace clause::runtime {
class ProcessDictionary final {
  public:
    struct Entry {
        // Words of terms on the owner's heap; the collector rewrites them in place.
        Word key;
        Word value;
    };

    // A hash index over the entries (process dictionary index), kept by the builtins once a linear search of the
    // entries would cost more; both vectors are empty for a small dictionary.
    struct Index {
        // The hash of each entry's key, by entry position; hashes of terms, so a collection leaves them valid.
        std::vector<std::uint32_t> hashes_;
        // Open-addressing slots of entry positions (linear probing), a power of two of them.
        std::vector<std::uint32_t> slots_;
    };

    ProcessDictionary() = default;
    ProcessDictionary(const ProcessDictionary &) = delete;
    ProcessDictionary &operator=(const ProcessDictionary &) = delete;
    ProcessDictionary(ProcessDictionary &&) = delete;
    ProcessDictionary &operator=(ProcessDictionary &&) = delete;
    ~ProcessDictionary() = default;

    // The entries in insertion order; erasing one moves the last entry into its place.
    std::vector<Entry> &entries() noexcept { return entries_; }

    // The hash index of the entries; the dictionary builtins keep it in step with them.
    Index &index() noexcept { return index_; }

    // Visit every key and value word as a root.
    template <typename Visitor> void visit(Visitor &&visit) {
        for (auto &entry : entries_) {
            visit(entry.key);
            visit(entry.value);
        }
    }

  private:
    // One entry per distinct key (exact equality).
    std::vector<Entry> entries_;
    // Finds an entry of a large dictionary without searching them all (process dictionary index).
    Index index_;
};
} // namespace clause::runtime
