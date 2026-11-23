// Added for the compile cache (plan step 62D4).
#include "compile_cache.hpp"
#include "../codegen/target.hpp"
#include "../project/paths.hpp"
#include <algorithm>
#include <array>
#include <iostream>

namespace clause::cli {
namespace {
// The stored value's format: parts "failed", "diagnostic" (in order) and, when outputs are kept, "triple",
// "extension", "startup" (the startup object's recipe, when there is one) and one part per output named by
// output_name.
constexpr std::uint32_t OUTCOME_FORMAT = 3;
// Output kinds as part names spell them, in OutputKind order.
constexpr std::array<std::string_view, 3> OUTPUT_KINDS{"object", "llvm_ir", "llvm_bitcode"};
constexpr std::string_view STARTUP = "+startup";

// Append an option to a key text when it is set.
void flag(std::string &text, const bool set, const std::string_view name) {
    if (set) {
        text += '\n';
        text += name;
    }
}

// The options a batch's compilation depends on, as one key part.
std::string options_text(const FrontendRequest &frontend, const bool outputs) {
    const auto &backend = frontend.backend;
    auto text = codegen::resolve_triple(backend.target_triple);
    text += "\nO" + std::to_string(static_cast<int>(backend.optimization.value_or(codegen::OptimizationLevel::none)));
    text += "\nemit " + std::to_string(backend.emit ? static_cast<int>(*backend.emit) : -1);
    flag(text, backend.disable_type_specialization, "no-type-specialization");
    flag(text, backend.debug_info, "debug-info");
    flag(text, backend.lto, "lto");
    flag(text, backend.keep_exports, "keep-exports");
    flag(text, backend.shell, "shell");
    flag(text, backend.with_crypto, "with-crypto");
    flag(text, backend.fips.has_value(), "fips");         // Added for crypto's FIPS mode.
    flag(text, !backend.no_bundled_epmd, "bundled-epmd"); // Added for programs without the bundled epmd.
    flag(text, backend.distribution, "distribution");     // Added for distribution from the node start options.
    for (const auto &id : backend.excluded_kernel_services) {
        text += "\nexclude-kernel-service " + id; // Added for opting out of kernel services.
    }
    // Of the runtime options, the batch depends on whether they make the program a node (liveness keeps every
    // export then) and on the carriers they name (their modules join the batch); the words themselves are in the
    // startup object alone, which a replay builds again (startup recipes).
    flag(text, backend.links_distribution(), "node");
    for (const auto &carrier : backend.carrier_modules()) {
        text += "\ncarrier " + carrier;
    }
    flag(text, frontend.executable_output.has_value(), "executable");
    flag(text, outputs, "outputs");
    if (frontend.entry) {
        text += "\nentry " + project::entry_spelling(frontend.entry->name_) + " " + frontend.entry->origin_;
    }
    return text + "\ntarget " + frontend.project_target;
}

// Where a batch's outcome is kept: in the build directory, by target (or "positional") and options, so builds of
// one target with other options keep their own entries.
cache::Address outcome_address(const FrontendRequest &frontend, const std::string &options) {
    const auto name = frontend.project_target.empty() ? std::string("positional") : frontend.project_target;
    return {*frontend.build_directory_, name + "@" + cache::hash_text(options).substr(0, 8), "compile"};
}

// An output's part name: its kind, "+startup" for the startup object, then ':' and the module name.
std::string output_name(const codegen::OutputBuffer &output) {
    return std::string(OUTPUT_KINDS.at(static_cast<std::size_t>(output.kind))) +
           (output.startup ? std::string(STARTUP) : "") + ":" + output.module_name;
}

// The output a part holds; none for a name output_name does not make.
std::optional<codegen::OutputBuffer> read_output(const cache::Part &part) {
    const auto colon = part.name_.find(':');
    std::string_view head = std::string_view(part.name_).substr(0, colon);
    const bool startup = head.ends_with(STARTUP);
    head.remove_suffix(startup ? STARTUP.size() : 0);
    const auto kind = std::ranges::find(OUTPUT_KINDS, head);
    if (colon == std::string::npos || kind == OUTPUT_KINDS.end()) {
        return std::nullopt;
    }
    codegen::OutputBuffer output{
        part.name_.substr(colon + 1), static_cast<codegen::OutputKind>(kind - OUTPUT_KINDS.begin()), {}, startup};
    const auto *data = reinterpret_cast<const std::byte *>(part.bytes_.data());
    output.bytes.assign(data, data + part.bytes_.size());
    return output;
}

// A startup recipe as a part's bytes: each field as "<size>:<bytes>", so words may hold any byte (startup recipes).
void put_field(std::string &text, const std::string_view field) {
    text += std::to_string(field.size());
    text += ':';
    text += field;
}

// The next field of a recipe's bytes, advancing past it; none when the bytes are damaged.
std::optional<std::string> take_field(std::string_view &text) {
    const auto colon = text.find(':');
    if (colon == std::string_view::npos || colon == 0 || colon > 12 ||
        !std::ranges::all_of(text.substr(0, colon), [](const char c) { return c >= '0' && c <= '9'; })) {
        return std::nullopt;
    }
    const auto size = static_cast<std::size_t>(std::stoull(std::string(text.substr(0, colon))));
    if (size > text.size() - colon - 1) {
        return std::nullopt;
    }
    std::string field(text.substr(colon + 1, size));
    text.remove_prefix(colon + 1 + size);
    return field;
}

// A recipe's flags in a fixed order, one character each.
std::string recipe_flags(const codegen::StartupRequest &recipe) {
    std::string flags;
    for (const bool set : {recipe.escript, recipe.crypto, recipe.crypto_fips, recipe.ssl, recipe.bundled_epmd}) {
        flags += set ? '1' : '0';
    }
    return flags;
}

// The bytes of a startup recipe: entry module index, function, arity, flags, the module count, the module names and
// then the runtime option words.
std::string encode_recipe(const codegen::StartupRequest &recipe) {
    std::string text;
    put_field(text, std::to_string(recipe.module));
    put_field(text, recipe.function);
    put_field(text, std::to_string(recipe.arity));
    put_field(text, recipe_flags(recipe));
    put_field(text, std::to_string(recipe.modules.size()));
    for (const auto &name : recipe.modules) {
        put_field(text, name);
    }
    for (const auto &word : recipe.runtime_options) {
        put_field(text, word);
    }
    return text;
}

// A decimal field's value; none unless it is all digits.
std::optional<std::size_t> number_of(const std::string &field) {
    if (field.empty() || field.size() > 12 ||
        !std::ranges::all_of(field, [](const char c) { return c >= '0' && c <= '9'; })) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::stoull(field));
}

// The fields of a recipe's bytes; none when they are damaged.
std::optional<std::vector<std::string>> recipe_fields(std::string_view text) {
    std::vector<std::string> fields;
    while (!text.empty()) {
        auto field = take_field(text);
        if (!field) {
            return std::nullopt;
        }
        fields.push_back(std::move(*field));
    }
    return fields;
}

// The recipe a part holds; none when it is damaged.
std::optional<codegen::StartupRequest> decode_recipe(const std::string_view text) {
    constexpr std::size_t HEAD = 5;
    const auto fields = recipe_fields(text);
    if (!fields || fields->size() < HEAD || (*fields)[3].size() != HEAD) {
        return std::nullopt;
    }
    const auto module = number_of((*fields)[0]);
    const auto arity = number_of((*fields)[2]);
    const auto names = number_of((*fields)[4]);
    if (!module || !arity || !names || *names > fields->size() - HEAD || *module >= *names) {
        return std::nullopt;
    }
    const auto &flags = (*fields)[3];
    const auto first = fields->begin() + HEAD;
    const auto options = first + static_cast<std::ptrdiff_t>(*names);
    codegen::StartupRequest recipe{*module,         (*fields)[1],    *arity,          flags[0] == '1',
                                   flags[1] == '1', flags[2] == '1', flags[3] == '1', flags[4] == '1'};
    recipe.modules.assign(first, options);
    recipe.runtime_options.assign(options, fields->end());
    return recipe;
}

// A stored outcome while its parts are read back.
struct Reading {
    CompileOutcome outcome;
    std::optional<std::string> triple;
    std::optional<std::string> extension;
    bool ssl = false;
    // The outputs in their stored order, and the startup object's recipe when the batch has one (startup recipes).
    std::vector<codegen::OutputBuffer> outputs;
    std::optional<codegen::StartupRequest> startup;
};

// Apply one part to the outcome being read; false when the part is damaged.
bool read_part(const cache::Part &part, Reading &reading) {
    if (part.name_ == "failed") {
        reading.outcome.failed = part.bytes_ == "1";
    } else if (part.name_ == "diagnostic") {
        reading.outcome.diagnostics.push_back(part.bytes_);
    } else if (part.name_ == "triple") {
        reading.triple = part.bytes_;
    } else if (part.name_ == "extension") {
        reading.extension = part.bytes_;
    } else if (part.name_ == "ssl") {
        reading.ssl = part.bytes_ == "1";
    } else if (part.name_ == "startup") {
        reading.startup = decode_recipe(part.bytes_);
        return reading.startup.has_value();
    } else {
        auto output = read_output(part);
        if (!output) {
            return false;
        }
        reading.outputs.push_back(std::move(*output));
    }
    return true;
}

// Give a replayed batch the startup object of this build's runtime options: the stored one when it was made for the
// same words, else one built from the stored recipe; false when that fails (startup recipes).
bool refresh_startup(Reading &reading, const StartupRefresh &refresh) {
    if (!reading.startup || reading.startup->runtime_options == refresh.options_) {
        return true;
    }
    const auto stored = std::ranges::find(reading.outputs, true, &codegen::OutputBuffer::startup);
    reading.startup->runtime_options = refresh.options_;
    auto rebuilt =
        stored == reading.outputs.end() ? std::optional<codegen::OutputBuffer>{} : refresh.rebuild_(*reading.startup);
    if (!rebuilt) {
        return false;
    }
    *stored = std::move(*rebuilt);
    return true;
}

// The outputs of a stored outcome as a complete result; none when one is refused.
std::optional<codegen::CompilationResult> result_of(std::vector<codegen::OutputBuffer> outputs) {
    codegen::CompilationResult result;
    for (auto &output : outputs) {
        if (!result.add_output(std::move(output))) {
            return std::nullopt;
        }
    }
    result.complete();
    return result;
}

// A stored outcome; none when damaged or when its startup object cannot be built for this build's runtime options.
// Outputs are kept when the outcome names its triple and extension.
std::optional<CompileOutcome> decode(const cache::Value &value, std::span<const std::filesystem::path> inputs,
                                     const StartupRefresh &refresh) {
    Reading reading;
    for (const auto &part : value.parts_) {
        if (!read_part(part, reading)) {
            return std::nullopt;
        }
    }
    if (!reading.triple || !reading.extension) {
        return std::move(reading.outcome);
    }
    auto result = refresh_startup(reading, refresh) ? result_of(std::move(reading.outputs)) : std::nullopt;
    if (!result) {
        return std::nullopt;
    }
    reading.outcome.compiled = Compiled{std::move(*result),
                                        std::move(*reading.triple),
                                        std::move(*reading.extension),
                                        std::vector<std::filesystem::path>(inputs.begin(), inputs.end()),
                                        reading.ssl,
                                        std::move(reading.startup)};
    return std::move(reading.outcome);
}
} // namespace

std::optional<CompileCache> compile_cache(std::span<const codegen::CompilationInput> inputs,
                                          const FrontendRequest &frontend) {
    const auto &backend = frontend.backend;
    if (!frontend.caches_ || !frontend.build_directory_ || backend.print_types || backend.inspect_ir()) {
        return std::nullopt;
    }
    const bool outputs = frontend.executable_output.has_value() || backend.emit.has_value();
    const auto options = options_text(frontend, outputs);
    cache::KeyBuilder key;
    key.add(CLAUSE_VERSION).add(cache::program_identity()).add(options);
    for (const auto &input : inputs) {
        if (input.fingerprint_.empty()) {
            return std::nullopt;
        }
        key.add(project::path_text(input.source_path)).add(input.fingerprint_);
        key.add(std::to_string(input.predefined_) + (input.escript ? " escript" : ""));
    }
    return CompileCache{&frontend.caches_->store(*frontend.build_directory_), outcome_address(frontend, options),
                        key.finish(), outputs, frontend.verbose};
}

std::optional<CompileOutcome> load_outcome(const CompileCache &cache, std::span<const std::filesystem::path> inputs,
                                           const StartupRefresh &refresh) {
    const auto found = cache.store_->get(cache.address_, cache.key_, OUTCOME_FORMAT);
    auto outcome = found.value_ ? decode(*found.value_, inputs, refresh) : std::nullopt;
    if (cache.verbose_) {
        const auto miss = found.value_ ? cache::Miss::corrupt : found.miss_;
        std::cerr << "[cache] " << (outcome ? "hit" : "miss") << " compile " << cache.address_.file_
                  << (outcome ? "" : ": " + std::string(cache::miss_text(miss))) << '\n';
    }
    return outcome;
}

void save_outcome(const CompileCache &cache, const CompileOutcome &outcome) {
    cache::Value value{OUTCOME_FORMAT, {{"failed", outcome.failed ? "1" : "0"}}};
    for (const auto &text : outcome.diagnostics) {
        value.parts_.push_back({"diagnostic", text});
    }
    if (cache.outputs_ && outcome.compiled) {
        value.parts_.push_back({"triple", outcome.compiled->triple});
        value.parts_.push_back({"extension", outcome.compiled->object_extension});
        value.parts_.push_back({"ssl", outcome.compiled->ssl ? "1" : "0"});
        if (outcome.compiled->startup) {
            value.parts_.push_back({"startup", encode_recipe(*outcome.compiled->startup)});
        }
        for (const auto &output : outcome.compiled->result.outputs()) {
            const auto *data = reinterpret_cast<const char *>(output.bytes.data());
            value.parts_.push_back({output_name(output), std::string(data, output.bytes.size())});
        }
    }
    cache.store_->put(cache.address_, cache.key_, value);
}
} // namespace clause::cli
