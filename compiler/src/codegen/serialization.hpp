#pragma once
#include "compilation.hpp"
#include <optional>

namespace clause::codegen {
// Capture verified assembly without replacing staged artifacts or changing compilation state.
std::optional<std::vector<OutputBuffer>> snapshot_ir(Compilation &compilation);
// Replace staged outputs with verified LLVM assembly or bitcode; object emission stays separate.
bool emit_ir(Compilation &compilation, OutputKind kind);
// The startup object alone, from a request without inputs whose `startup` is a complete recipe (its `modules`
// filled in by an earlier lowering); none when it cannot be built. Added for startup recipes: a batch replayed from
// the compile cache gets the startup object of the build's own runtime options.
std::optional<OutputBuffer> startup_output(CompilationRequest request);
} // namespace clause::codegen
