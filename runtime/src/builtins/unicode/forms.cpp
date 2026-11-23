#include "../../memory/heap_object.hpp"
#include "../portions.hpp"
#include "../text.hpp"
#include "../typed.hpp"
#include "code_points.hpp"
#include "normalize.hpp"
#include "tables.hpp"
#include <algorithm>
#include <array>
#include <boost/container/small_vector.hpp>
#include <clause/abi/equality.hpp>
#include <string>
#include <vector>

// unicode_util's chardata walks and unicode's normalization and property functions as builtins (plan 21 step LIB4B,
// docs/builtins.md#unicode-util): the term-level cp/1, gc/1, nf* forms and case mappings, and the loops OTP's
// unicode module runs over them.
namespace clause::runtime::builtins::unicode {
namespace {
// Property bits of flags_of (unicode_util.erl's macros).
constexpr std::uint32_t WHITESPACE = 2;
constexpr std::uint32_t OTHER_ID_START = 4;
constexpr std::uint32_t OTHER_ID_CONTINUE = 8;
constexpr std::uint32_t PATTERN_SYNTAX_LETTER = 16;

Term cp1(ProcessContext &context, const Term &data) { return cp_term(context, data); }

Term gc1(ProcessContext &context, const Term &data) { return gc_term(context, data); }

// unicode_util:nfd/1, nfkd/1, nfc/1 and nfkc/1.
template <Form F> Term normalized1(ProcessContext &context, const Term &data) {
    return normalized_term(context, data, F);
}

// unicode_util:uppercase/1, lowercase/1, titlecase/1 and casefold/1.
template <Case C> Term cased1(ProcessContext &context, const Term &data) { return mapped_first(context, data, C); }

// The normalized code points of a text; short texts stay inline (unicode small buffers).
using Text = boost::container::small_vector<char32_t, 32>;

// The code points of a cluster term appended.
void append_cluster(Text &codes, const Term &cluster) {
    if (cluster.is_integer()) {
        codes.push_back(static_cast<char32_t>(*cluster.integer_value()));
        return;
    }
    for (Term rest = cluster; rest.is_cons(); rest = rest.tail_unchecked()) {
        codes.push_back(static_cast<char32_t>(*rest.head_unchecked().integer_value()));
    }
}

// The normalized text as a list of code points or a UTF-8 binary.
Term text_term(ProcessContext &context, const Text &codes, bool binary) {
    TermFactory factory(context);
    if (binary) {
        std::string text;
        for (const auto code : codes) {
            // A surrogate has no UTF-8 form: OTP's binary construction fails with badarg.
            if (code >= 0xD800 && code <= 0xDFFF) {
                bad_argument();
            }
            encode(code, text);
        }
        return need(factory.binary(std::as_bytes(std::span(text))));
    }
    // Code points are small integers: the list is built from their words (unicode word-level forms).
    boost::container::small_vector<Word, 32> items;
    items.reserve(codes.size());
    for (const auto code : codes) {
        items.push_back(*abi::v1::NativeIntegerEncoding::encode(static_cast<std::int64_t>(code)));
    }
    return need(factory.list_of_words(items, need(factory.nil())));
}

// A code point read from a list cell, with its property bits (unicode word-level forms).
struct Point {
    char32_t code;
    std::uint32_t bits;
};

bool is_cons(Word list) noexcept { return (list & static_cast<Word>(abi::v1::primary_mask)) == abi::v1::list_tag; }

// The code point heading a validated list, read in place; none for the end or any other head.
std::optional<Point> point_at(Word list) {
    const auto value = is_cons(list) ? small(detail::TermAccess::trusted(list)[0]) : std::nullopt;
    if (!value || *value < 0 || *value > 0x10FFFF) {
        return std::nullopt;
    }
    const auto code = static_cast<char32_t>(*value);
    return Point{.code = code, .bits = flags_of(code)};
}

// Whether a list is code points a form leaves as they are, up to its proper end: such a text is its own normal
// form (ASCII for every form, Latin-1 for nfc), and the list answer is the list itself.
bool already_normal(const Term &data, Form form) {
    const std::int64_t last = form == Form::nfc ? 255 : 127;
    auto rest = data.word();
    for (; is_cons(rest); rest = detail::TermAccess::trusted(rest)[1]) {
        const auto value = small(detail::TermAccess::trusted(rest)[0]);
        if (!value || *value < 0 || *value > last) {
            return false;
        }
    }
    return rest == abi::v1::empty_list;
}

// Normalize the leading code points of a list that are clusters of their own, reading its cells as words with no
// term per cluster; the answer is the first cell left to the cluster walk (unicode word-level forms).
Term plain_prefix(ProcessContext &context, const Term &data, Form form, Text &codes) {
    auto rest = data.word();
    auto current = point_at(rest);
    while (current) {
        const auto after = detail::TermAccess::trusted(rest)[1];
        const auto next = point_at(after);
        const bool readable = next || after == abi::v1::empty_list;
        if (!readable || !lone_cluster(current->code, current->bits, next ? next->bits : 0)) {
            break;
        }
        append_normalized(context, current->code, form, codes);
        rest = after;
        current = next;
    }
    return detail::TermAccess::make(rest);
}

// unicode's characters_to_nf*_list and _binary loops: the normalized text; {error, Converted, Rest} at invalid UTF-8.
Term normalized_text(ProcessContext &context, const Term &data, Form form, bool binary) {
    if (data.is_cons()) {
        need(detail::TermAccess::validate(data));
        if (!binary && already_normal(data, form)) {
            return data;
        }
    }
    Text codes;
    auto next = normalized_term(context, plain_prefix(context, data, form, codes), form);
    while (next.is_cons()) {
        append_cluster(codes, next.head_unchecked());
        next = normalized_term(context, plain_prefix(context, next.tail_unchecked(), form, codes), form);
    }
    auto converted = text_term(context, codes, binary);
    if (next.is_nil()) {
        return converted;
    }
    TermFactory factory(context);
    const std::array items{need(factory.atom("error"_atom)), converted, need(next.tuple_element(1))};
    return need(factory.tuple(items));
}

// Whether a failure is an Erlang error the unicode functions turn into badarg (OTP's catch error:_).
bool error_class(const BuiltinFailure &failure) {
    return !failure.term && failure.reason != abi::v1::ErrorReason::raised_exit &&
           failure.reason != abi::v1::ErrorReason::raised_throw;
}

// unicode:characters_to_nfc_list/1 and its siblings: badarg for anything the walk cannot read.
template <Form F, bool Binary> Term characters_to_form(ProcessContext &context, const Term &data) {
    try {
        return normalized_text(context, data, F, Binary);
    } catch (const BuiltinFailure &failure) {
        if (!error_class(failure)) {
            throw;
        }
        bad_argument();
    }
}

// The code point argument of the property functions, read from its word; badarg for anything else.
char32_t code_point_of(Word word) {
    const auto value = small(word);
    if (!value || *value < 0 || *value > 0x10FFFF) {
        bad_argument();
    }
    return static_cast<char32_t>(*value);
}

// The general categories of one group, or the one of that group named `name`, as bits by category index: the
// property functions test a category against them without comparing names (unicode word-level forms).
constexpr std::uint32_t categories(std::string_view group, std::string_view name = {}) {
    std::uint32_t bits = 0;
    for (std::size_t index = 0; index < unicode_tables::CATEGORIES.size(); ++index) {
        const auto &[its_group, its_name] = unicode_tables::CATEGORIES.at(index);
        if (its_group == group && (name.empty() || its_name == name)) {
            bits |= std::uint32_t{1} << index;
        }
    }
    return bits;
}

constexpr std::uint32_t LETTER = categories("letter");
constexpr std::uint32_t LETTER_MODIFIER = categories("letter", "modifier");
constexpr std::uint32_t NUMBER = categories("number");
constexpr std::uint32_t NUMBER_LETTER = categories("number", "letter");
constexpr std::uint32_t NUMBER_OTHER = categories("number", "other");
constexpr std::uint32_t MARK = categories("mark");
constexpr std::uint32_t MARK_ENCLOSING = categories("mark", "enclosing");
constexpr std::uint32_t CONNECTOR = categories("punctuation", "connector");

// The category of a code point as its bit.
std::uint32_t category_bit(char32_t code) { return std::uint32_t{1} << category_index(code); }

bool has(char32_t code, std::uint32_t bit) { return (flags_of(code) & bit) != 0; }

bool ascii_letter(char32_t code) { return (code >= 'a' && code <= 'z') || (code >= 'A' && code <= 'Z'); }

// unicode:is_whitespace/1: OTP's low code points first, nothing else below 5001, then the table.
bool whitespace(char32_t code) {
    constexpr std::array<char32_t, 8> LOW{9, 10, 11, 12, 13, 32, 133, 160};
    // Kept sorted for the binary search (optimization step OPTM.1).
    static_assert(std::ranges::is_sorted(LOW));
    if (std::ranges::binary_search(LOW, code)) {
        return true;
    }
    return code > 5000 && has(code, WHITESPACE);
}

// unicode_util:is_letter_not_pattern_syntax/1.
bool letter_not_pattern_syntax(char32_t code) { return !has(code, PATTERN_SYNTAX_LETTER); }

// unicode:is_id_start/1 above ASCII: letters and letter numbers, Other_ID_Start, no pattern syntax.
bool id_start(char32_t code) {
    const auto category = category_bit(code);
    if ((category & NUMBER_LETTER) != 0) {
        return true;
    }
    if ((category & LETTER) != 0) {
        return (category & LETTER_MODIFIER) == 0 || letter_not_pattern_syntax(code);
    }
    return has(code, OTHER_ID_START);
}

// unicode:is_id_continue/1 above ASCII for the categories it lists.
std::optional<bool> id_continue_listed(char32_t code, std::uint32_t category) {
    if ((category & CONNECTOR) != 0 || (category & MARK & ~MARK_ENCLOSING) != 0) {
        return true;
    }
    if ((category & NUMBER) != 0) {
        return (category & NUMBER_OTHER) == 0 || has(code, OTHER_ID_CONTINUE);
    }
    if ((category & LETTER) != 0) {
        return (category & LETTER_MODIFIER) == 0 || letter_not_pattern_syntax(code);
    }
    return std::nullopt;
}

// unicode:is_id_continue/1 above ASCII: the listed categories, else Other_ID_Start or Other_ID_Continue.
bool id_continue(char32_t code) {
    return id_continue_listed(code, category_bit(code))
        .value_or(has(code, OTHER_ID_START) || has(code, OTHER_ID_CONTINUE));
}

// The property functions are raw bodies: the code point is read from its word and the answer is a fixed atom word,
// with no term on the way (unicode word-level forms).
Word boolean(bool value) { return value ? abi::v1::true_atom : abi::v1::false_atom; }

Word category1(ProcessContext &context, Arguments arguments) {
    return category_term(context, code_point_of(arguments[0])).word();
}

Word is_whitespace1(ProcessContext & /*context*/, Arguments arguments) {
    return boolean(whitespace(code_point_of(arguments[0])));
}

Word is_id_start1(ProcessContext & /*context*/, Arguments arguments) {
    const auto code = code_point_of(arguments[0]);
    return boolean(code < 128 ? ascii_letter(code) : id_start(code));
}

Word is_id_continue1(ProcessContext & /*context*/, Arguments arguments) {
    const auto code = code_point_of(arguments[0]);
    const bool ascii = ascii_letter(code) || (code >= '0' && code <= '9') || code == '_';
    return boolean(code < 128 ? ascii : id_continue(code));
}

constexpr std::array UNICODE_FORM_BUILTINS{
    typed_entry<cp1>("unicode_util", "cp"),
    typed_entry<gc1>("unicode_util", "gc"),
    typed_entry<normalized1<Form::nfd>>("unicode_util", "nfd"),
    typed_entry<normalized1<Form::nfkd>>("unicode_util", "nfkd"),
    typed_entry<normalized1<Form::nfc>>("unicode_util", "nfc"),
    typed_entry<normalized1<Form::nfkc>>("unicode_util", "nfkc"),
    typed_entry<cased1<Case::upper>>("unicode_util", "uppercase"),
    typed_entry<cased1<Case::lower>>("unicode_util", "lowercase"),
    typed_entry<cased1<Case::title>>("unicode_util", "titlecase"),
    typed_entry<cased1<Case::fold>>("unicode_util", "casefold"),
    typed_entry<characters_to_form<Form::nfc, false>>("unicode", "characters_to_nfc_list"),
    typed_entry<characters_to_form<Form::nfc, true>>("unicode", "characters_to_nfc_binary"),
    typed_entry<characters_to_form<Form::nfd, false>>("unicode", "characters_to_nfd_list"),
    typed_entry<characters_to_form<Form::nfd, true>>("unicode", "characters_to_nfd_binary"),
    typed_entry<characters_to_form<Form::nfkc, false>>("unicode", "characters_to_nfkc_list"),
    typed_entry<characters_to_form<Form::nfkc, true>>("unicode", "characters_to_nfkc_binary"),
    typed_entry<characters_to_form<Form::nfkd, false>>("unicode", "characters_to_nfkd_list"),
    typed_entry<characters_to_form<Form::nfkd, true>>("unicode", "characters_to_nfkd_binary"),
    BuiltinEntry{"unicode", "category", 1, &guarded<category1>},
    BuiltinEntry{"unicode", "is_whitespace", 1, &guarded<is_whitespace1>},
    BuiltinEntry{"unicode", "is_id_start", 1, &guarded<is_id_start1>},
    BuiltinEntry{"unicode", "is_id_continue", 1, &guarded<is_id_continue1>},
};
} // namespace
} // namespace clause::runtime::builtins::unicode

namespace clause::runtime {
std::span<const BuiltinEntry> unicode_form_builtins() noexcept { return builtins::unicode::UNICODE_FORM_BUILTINS; }
} // namespace clause::runtime
