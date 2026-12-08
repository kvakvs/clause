# Abstract / Intent of Clause Project

This project researches and implements a new target language for LLVM (Clang is assumed to be
available) which is latest Erlang version 29. Supported platforms: Windows (x86 targets), Linux (for
x86 and ARM targets), MacOS for Apple Silicon ARM targets.

The expected modules this project will have:

- Preprocessor of Erlang
- Parser of Erlang
- Compiler/transformer of Erlang abstract code into LLVM abstract code
- Tests?
- Interface between compiler stages to be either text or internal parsed data format. Intermediate
  stage parsers can be done later do not plan more than directory source locations for them.

# Extra Resources

`references/otp` is a gitignored clone of Erlang OTP source repository used to look at tests and
other implementation details to comply with.

Track the latest official `maint-29` branch, not a fixed release tag or `master`. At the start of
future OTP-dependent work, check upstream and refresh the pin when the branch advances. Keep
`references/otp-pin.cmake`, the checkout, corpus hashes, grammar evidence and current documentation
synchronized; follow `docs/otp-reference.md`. Preserve historical validation records with their
original revisions. Never silently change the reference during configuration or tests.

# End Goal

The source code of existing pure Erlang projects will be buildable via LLVM into runnable
executables which retain most of Erlang features (isolated memory, process execution and task
switching, message passing, garbage collection etc). The support for dynamic code loading and code
upgrades can be implemented as separate dynamic SO/DLL modules, or dropped.

# Constitution

The project principles (clean-room rewrite without OTP licensed code, compatibility with documented
Erlang/OTP, performance, black-box testing, readable low-complexity code, naming style) are in
[.specify/memory/constitution.md](.specify/memory/constitution.md). Follow it on every task; this
file holds only operational guidance and must not contradict it.

# Questions to Answer

(Replace text here in place as the answers are derived)

- Implementation language: C++23 for the preprocessor, parser, compiler tool, and a separately built
  C++ runtime. Use CMake; all project targets treat compiler warnings as errors.
- Project structure: compiler executable `clau` and separate runtime library `clause_runtime`, in
  one repository. See `README.md` for current usage, `.agents/00-finished.md` for completed work and
  the outstanding compiler/runtime checklist. Stages exchange internal owned data; public
  interchange remains deferred.
- Future directories: `compiler/`, `runtime/`, `abi/`, `cmake/`, `tests/`, `examples/`, and `docs/`;
  see `.agents/files.md` for component locations. Intermediate stage readers have reserved directory
  locations only.

Use `.agents/aimemory.md` for AI notes and memory, this file will not be read by humans.

## Important: Use of subagents

- There is Codex CLI available, use `gpt-6.2-sol` for text preparation and processing. 
- Subagents for simpler tasks such as search, doc cleanup, review, mechanical edits -
  run on a faster model such as `claude-sonnet-5-5`; Claude Code applies this through `CLAUDE_CODE_SUBAGENT_MODEL` in `.claude/settings.json`
- When running Fable model:
  - Use smart subagents for more demanding tasks should use `claude-opus-5-5`
- Override per task only when the work needs deeper reasoning.

## Plans and Records (lazy references)

Do not read these at the start of every task. Open one only when the task names its plan or step
code (`OPT…`, `LIB…`, `OPTC…`, `DIST…`, plan 11 step numbers), or when a step is finished and must be
recorded. Read only the section you need.

- Open work, one file per plan:
  - [11-plan.md](.agents/11-plan.md): plan 11 leftovers (inference, validation, platforms,
    parse transforms)
  - [20-opt.md](.agents/20-opt.md): runtime and code generation optimizations
  - [21-lib.md](.agents/21-lib.md): Clause's own erts, kernel and stdlib
  - [22-opt-compiler.md](.agents/22-opt-compiler.md): compiler performance
  - [30-dist.md](.agents/30-dist.md): network distribution in the runtime and libraries
- Finished work: [00-finished.md](.agents/00-finished.md) is the index, with the per-plan
  [11-finished.md](.agents/11-finished.md), [20-finished.md](.agents/20-finished.md),
  [21-finished.md](.agents/21-finished.md) and [22-finished.md](.agents/22-finished.md).
  Rejected steps are in [00-reject.md](.agents/00-reject.md).

## Artifacts Produced

- Maintain a compact architecture overview in `.agents/arch.md` update it after major changes.
  Compact the contents sometimes.
- Maintain a compact file list and overview of which large group of modules does what, and which
  exact file implements what in `.agents/files.md`, keep this file updated, and compact its contents
  sometimes.

## When Coding

- Never hardcode mangled C++ symbols (`?name@@...`, `_Z...`). Declare each runtime service called
  from generated code once in `compiler/src/codegen/runtime_symbols.hpp` as a
  `mangling::Function<...>` alias mirroring its `abi/include` declaration, and emit it via
  `services::symbol<services::X>(triple)`. Extend `compiler/include/clause/compiler/mangling.hpp`
  when a new signature shape is needed, and add the expected spellings, checked against Clang for
  every target ABI and width, to `tests/compiler/codegen/mangling.cpp`.
- Feature tags in new code prefer feature names over feature codes.
- Before a clean commit, run `cmake --build build/debug --target check-quality` in a freshly
  configured build with both compiler and runtime enabled.
  - Minimize count of files impacted by full rechecking to only modified files and direct includes.
  - Run full clang-tidy/Lizard less frequently, once every 20 commits or once per implemented plan
    phase whichever comes first.
- Before commit
  - Format C++ with the makefile target 'format' or clang-format.
  - Format .ERL and terms files with a local copy of [erlfmt](https://github.com/WhatsApp/erlfmt)
    under 'thirdparty/tools/'; install it there if missing.
- IMPORTANT: Do not add "co-authored by" in commit messages.

## Windows Toolchain

Plain shells (PowerShell, Git Bash) do not have MSVC, the SDK or `vswhere` on `PATH`. Locate Visual
Studio with
`"C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`
(currently `C:\Program Files\Microsoft Visual Studio\18\Community`), then run build/test/quality
commands from a `.cmd` script that first calls
`"<installationPath>\VC\Auxiliary\Build\vcvars64.bat" >nul` and prepends `C:\Program Files\LLVM\bin`
to `PATH`; launch it with `cmd /c <full path>.cmd`. The `'vswhere.exe' is not recognized` line
printed by `vcvars64.bat` is harmless.

## Testing Strategy

- **WHEN WORKING ON LIBRARIES** Prioritize library own tests and if known, dependant libraries first
  as the quality gate. Postpone fast/full test as long as possible if there are no changes to either
  the clau compiler or the runtime.
  - Vice versa: When working on compiler and runtime, postpone library tests till full test/
    quality gate is run.
- Preserve existing useful tests unless equivalent behavioral coverage replaces them.
- Test tiers (times at `ctest -j 12`, see `docs/validation.md#gate-baselines`): the fast gate
  (`ctest --preset debug-fast`, about 2 minutes) per step; one area's golden cases
  (`ctest -L mnesia`, labels in `tests/compiler/executables/areas.cmake`) for library work; the full
  gate (about 45 minutes) at phase completion. The fast gate stays fast: a test of more than about
  10 s alone is `full_only` unless it is in the golden smoke set, and after a gate run the costliest
  tests in `build/debug/Testing/Temporary/CTestCostData.txt` are moved or cut. Test programs wait
  for events instead of sleeping and use iteration counts just above the threshold they test.
- CPU budget: builds, clang-tidy and test runs together use at most 3/4 of the logical cores (24 of
  32 here), leaving 1/4 (the E-cores are enough) so that the machine stays responsive. Run heavy
  jobs one after another, never several at once (a build, quality gate or test suite each alone).
  Count threads, not tests: `ctest -j N` limits tests, but each test may run `clau` (one worker per
  hardware thread without `--jobs`), linkers and nested builds, so choose `-j` so that their threads
  fit the budget, and start the run at below-normal priority. A test that times out in a loaded run
  means the run exceeded the budget: rerun it alone before treating it as a failure.
- Keep test disk writes low. Test programs (main-build test executables and the nested CMake
  consumers under `build/*/tests`) are rebuilt by test runs and are built without debug information:
  no PDB files unless `-DCLAUSE_TEST_DEBUG_INFO=ON`. A PDB only helps to debug a crash, so when a
  test program crashes, reconfigure with that option, rebuild and rerun the test to get one, then
  switch it back off. `clau`, compiler and runtime libraries keep their debug information. `clau`
  and the compiler libraries are optimized even in Debug (`CLAUSE_OPTIMIZED_COMPILER=ON`); when
  `clau` crashes, reconfigure with `-DCLAUSE_OPTIMIZED_COMPILER=OFF` to investigate, then switch it
  back on.
- Nested test consumers link the runtime the parent build already compiled:
  `include("${RUNTIME_TARGETS}")` (passed by `TestHost.cmake` through `host_configure_args`)
  provides `Clause::generated_program` and `Clause::abi`. Never `add_subdirectory` the repository
  into a new test to rebuild the runtime; only `runtime_link` does that, to prove the standalone
  LLVM-free runtime build, and the `examples/compile` example shows it to users.
- Update existing test programs that still exit silently to print `<program name>: ok`.
- When long (full) test suite is running. Report progress at least every estimated and approximate
  25% (estimate the percentage from previous runs)
