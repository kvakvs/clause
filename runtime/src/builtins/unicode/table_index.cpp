#include "tables.hpp"
#include <functional>

// Lookups of the Unicode tables by code point through a block index (unicode block index): the tables are sorted
// runs of thousands of entries, and a binary search over a whole table was most of unicode:is_whitespace/1,
// is_id_start/1 and category/1.
namespace clause::runtime::builtins::unicode_tables {
namespace {
constexpr char32_t LAST_CODE_POINT = 0x10FFFF;

// Where the entries of each block of 256 code points begin in a table sorted by code point, so that a lookup
// searches one block's few entries instead of the whole table.
class BlockIndex final {
  public:
    // `last` gives the highest code point an entry covers.
    template <typename Entry, typename Last> BlockIndex(std::span<const Entry> entries, Last last) {
        std::uint32_t at = 0;
        for (std::size_t block = 0; block < starts_.size(); ++block) {
            while (at < entries.size() && std::invoke(last, entries[at]) < block * BLOCK) {
                ++at;
            }
            starts_.at(block) = at;
        }
    }

    // The first position whose entry's last code point (`last`) reaches the code point `code`.
    template <typename Entry, typename Last>
    std::size_t first_reaching(std::span<const Entry> entries, char32_t code, Last last) const noexcept {
        const auto block = code / BLOCK;
        std::size_t low = starts_.at(block);
        std::size_t high = starts_.at(block + 1);
        while (low < high) {
            const auto middle = low + (high - low) / 2;
            if (std::invoke(last, entries[middle]) < code) {
                low = middle + 1;
            } else {
                high = middle;
            }
        }
        return low;
    }

  private:
    static constexpr std::size_t BLOCK = 256;
    // The first entry whose last code point is in the block or after it, per block and for one block past the end.
    std::array<std::uint32_t, ((LAST_CODE_POINT + 1) / BLOCK) + 1> starts_{};
};

// The value of the range holding `code`, or `fallback`.
std::uint32_t value_at(std::span<const Range> ranges, const BlockIndex &index, char32_t code,
                       std::uint32_t fallback) noexcept {
    if (code > LAST_CODE_POINT) {
        return fallback;
    }
    const auto at = index.first_reaching(ranges, code, &Range::last);
    return at < ranges.size() && ranges[at].first <= code ? ranges[at].value : fallback;
}
} // namespace

std::uint32_t flags_at(char32_t code) noexcept {
    static const BlockIndex index(flag_ranges(), &Range::last);
    return value_at(flag_ranges(), index, code, 0);
}

std::uint32_t category_at(char32_t code) noexcept {
    static const BlockIndex index(category_ranges(), &Range::last);
    return value_at(category_ranges(), index, code, NOT_ASSIGNED);
}

std::uint32_t class_at(char32_t code) noexcept {
    static const BlockIndex index(class_ranges(), &Range::last);
    return value_at(class_ranges(), index, code, 0);
}

const Decomposition *decomposition_at(char32_t code) noexcept {
    static const BlockIndex index(decompositions(), &Decomposition::code_point);
    if (code > LAST_CODE_POINT) {
        return nullptr;
    }
    const auto entries = decompositions();
    const auto at = index.first_reaching(entries, code, &Decomposition::code_point);
    return at < entries.size() && entries[at].code_point == code ? &entries[at] : nullptr;
}
} // namespace clause::runtime::builtins::unicode_tables
