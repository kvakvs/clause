# Compilation

`clau` compiles Erlang/OTP 29 modules through LLVM to verified IR, bitcode or
native objects. `-o/--output` links positional inputs (or one selected project
target), their [entry](executables.md) startup object and the runtime into an
executable ([linking](executables.md#linking)); project builds link executable
targets to their manifest outputs ([projects](projects.md#executables)). Emitted
objects can also run through a C++ harness linked with the runtime (see the
example below).

## Accepted source subset

Named modules of the ordinary OTP 29 language: ordered function clauses with
[patterns](patterns.md) and [guards](guards.md); matches, constructors,
operators and builtins ([builtins](builtins.md)); `case`, `if`, `receive`,
`catch`, `try ... of ... catch Class:Reason:Stack ... after` with
[stack traces](abi.md#stack-traces), `maybe ... else ... end`; list, binary and
map comprehensions ([patterns](patterns.md#comprehensions)); tuple and
[native records](native-records.md); [funs](funs.md), local, remote and dynamic
calls (`M:F(...)`, `apply/2,3`); [processes](processes.md) and
[ports](ports.md). Calls run on explicit process frames with proper tail calls
([execution model](execution-model.md#implementation)); body recursion is
bounded by the process stack (uncapped by default), not the native stack.
Modules a batch names but does not declare come from the [library](libraries/library.md).
Comprehension match qualifiers of the experimental `compr_assign` feature are
rejected as `[heap expressions] notimpl`.

Accepted attributes: `module`, `export`, `file`, tuple and native `record`,
`export_record`, `import_record`, type/spec forms, `doc`/`moduledoc`,
`behaviour`/`behavior` ([behaviours](semantic.md#behaviours)), any informational
attribute (`vsn`, `author`, `copyright`, `deprecated`, `dialyzer`, user-defined
`-name(Term)`; kept for
[`module_info(attributes)`](semantic.md#predefined-functions)),
`-import(Module, [F/A, ...])` ([imports](semantic.md#imports)) and `-compile`
with options that change nothing Clause emits: `{no_auto_import, ...}`, warning
options (`nowarn_*`, `warn_*`, `{nowarn_unused_function, [...]}`) and
optimization, debug and reporting hints (`inline`, `{inline, [F/A]}`,
`{inline_size, N}`, `{inline_effort, N}`, `inline_list_funcs`, `debug_info`,
`deterministic`, `report*`, `verbose`, HiPE's `native` and `no_native`, which
OTP ignores too, ...) and Clause's own
`{clause_liveness, strict}` ([strict liveness](#strict-liveness)).
`export_all` exports every function of the module, with OTP's warning
`export_all flag enabled - all functions will be exported` at each `-compile`
attribute holding it unless `nowarn_export_all` is given (plan 21 step MIM9c).
`{parse_transform, Module}` runs
the transform on the host Erlang/OTP before analysis
([parse transforms](transforms.md)). `-on_load(F/0)` names a function the
program runs before its entry ([on-load functions](executables.md#on-load-functions));
erl_lint's errors reject an undefined function, another arity, a second
attribute or a badly formed one (plan 21 step MIM9d). `nifs`, other
`compile` options and parameterized modules are rejected; the diagnostic names
them, for example
`[behavior-changing attributes] notimpl [module="m"] [operation="-compile option {d, 'X', 1}"]`.
Every module gets `module_info/0,1`. Sources starting with `#!` follow
[escript rules](executables.md#escripts) (implicit module and `main/1` export,
`-mode` accepted). Type/spec forms are analyzed but never change generated code.
Syntax-only modes (`--parse-check`, `--print-ast`, `--print-source`, ...) accept
the full grammar.

## Strict liveness

`-compile({clause_liveness, strict}).` tells [export liveness](executables.md#export-liveness)
that the module never names the code it calls through its own atoms. Its atom
literals keep no other module's exports (its own name still keeps its own, as
error tuples name it for `format_error/1`), its record tags none, and its
atom-producing builtins and `binary_to_term/1,2` count neither as a source of
module names nor as a dynamic call. Nor may it pass other modules' names to
builtins that call them by name, such as `spawn/4` with a node or
`erlang:get_module_info/1,2`. Its own calls by name still count:
`M:F(...)` or `apply/3` with a literal module and a runtime function keep that
module's exports, and calls with a runtime module are dynamic calls, reaching
the modules other modules' atoms name.

The option changes no generated code, only which exports an executable keeps.
A wrong promise leaves out an export the module calls by name, which then
raises `undef`. Without it, `file:io_request/3`'s `apply/3` and `epp`'s
`list_to_atom/1` kept every export of a program that preprocesses a file, all
of `erl_eval` included; with it (and `-if` conditions evaluated in C++) its
extra compile time over a hello-world drops by about 40%. Library modules set
it where their atoms are only data; each module's comment beside the option
says why:

| Module | Its atoms |
| --- | --- |
| `kernel/clause_disk_log` | Reasons and tags of the log files |
| `kernel/clause_logger_h` | Configuration keys and registered names; it calls `logger_formatter` directly and other handler and formatter modules by the configuration's names |
| `kernel/clause_socket_options` | Option names and value tags (`{code, Code, Type}` kept all of `code`, and through it `erl_eval`, in every socket program) |
| `kernel/disk_log` | Requests and reasons of the log process |
| `kernel/file` | Error reasons, request tags; the modules an io request names are the requester's atoms |
| `kernel/global` | Registered names, application names, message tags; resolve methods are funs or tuples the callers name |
| `kernel/logger_formatter` | Template keys, metadata keys, `re` options |
| `kernel/logger_std_h` | Handler types (`file`, `standard_io`) and configuration keys |
| `kernel/net_adm` | Registered names, node names, application names; it calls `erl_epmd` directly and a configured epmd module by the configuration's name |
| `stdlib/epp` | Token and macro names, the machine, application names |
| `stdlib/erl_error` | An atom placeholder in printed argument lists; `error_info` names the raising code's modules |
| `stdlib/erl_features` | The feature list of a beam file |
| `stdlib/erl_tar` | Tar options, header fields, error atoms |
| `stdlib/gen` | Registration scopes; the behaviour and callback modules come from the callers |
| `stdlib/gen_server` | Registration scopes, report keys, error tags; the callback module comes from the caller |
| `stdlib/proc_lib` | Initial calls of reports, argument placeholders, report keys; the code it starts comes from the callers |
| `stdlib/re` | Options (`global` kept all of `global`) and error tags |
| `stdlib/supervisor` | Strategies, report keys, error tags; the callback module and the children's `{M, F, A}` come from the callers |
| `stdlib/sys` | Debug options and request tags; the process's module comes from the caller |
| `stdlib/win32reg` | Registry commands and reasons |
| `stdlib/zip` | Zip options, I/O requests, error atoms |
| `stdlib/zstd` | Parameter keys, frame types, results |

Modules reviewed and left without it, because their atoms do name code they or
others call (plan 11 step CLAU12c): `logger` and `clause_logger` (`application`,
which they call by a runtime name, and the default handler `logger_std_h` and
formatter `logger_formatter`), `error_logger` (the handlers `error_logger_file_h`
and `logger_std_h` it adds by name), `application_controller` (the kernel
application's callback module `kernel`, and `clause_applications`, called by a
runtime name), the generated `clause_applications` (each resource's `mod` and
`env` name code; its lists of the library applications' modules are data, but
`application_controller`, their only reader, keeps every export through
`erl_eval` anyway), `kernel` and `erl_distribution` (child specifications),
`filelib` (it calls `file` or `erl_prim_loader` by a runtime module name),
`net_kernel` (carrier modules named by `list_to_atom/1`) and `erl_eval` (an
evaluator calls what the evaluated code names). The `?LOG_*` macros put the
location key `file` in a map: in a module without the option it keeps every
export of `file`, whose `eval` and `script` functions reach `erl_eval`.

## Run the compiled-module example

`client:main/1` makes the example a program:

```sh
./build/debug/bin/clau -O2 -o build/demo examples/compile/answer.erl examples/compile/client.erl
./build/demo     # prints 42, -7 and {record,map,binary,list,integer,other}
```

The same modules also run through a C++ harness. From a Windows x64 Developer
PowerShell with the built compiler:

```powershell
$tool = './build/debug/bin/clau.exe'
& $tool -O0 --emit obj --artifact-dir build/example-aot examples/compile/answer.erl examples/compile/client.erl
cmake -S examples/compile -B build/example-native -G Ninja -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Debug "-DGENERATED_DIR:PATH=$((Resolve-Path build/example-aot).Path)"
cmake --build build/example-native
./build/example-native/bin/Debug/compiled_modules.exe
```

It prints `42`, `-7`, `record`, `map`, `binary`, `list`, `integer`, `other`, one
per line. The harness registers modules explicitly, creates a context and
decodes results; it is an example host, not a production entry point. On Unix
use `build/debug/bin/clau`, `clang++` and
`-DGENERATED_DIR="$PWD/build/example-aot"`. The example builds the runtime
itself; `-DRUNTIME_TARGETS=build/debug/ClauseRuntimeTargets.cmake` links the
runtime a Clause build already compiled instead. CTest `codegen_examples` runs
these commands at every policy (O0 and O2 in fast mode), with the parent
build's runtime.

Other actions on the same sources:

```powershell
& $tool -O2 --emit llvm-ir --artifact-dir build/example-ir examples/compile/answer.erl examples/compile/client.erl
& $tool --print-types --verbose examples/compile/answer.erl examples/compile/client.erl
& $tool --print-ir --print-optimized-ir examples/compile/answer.erl examples/compile/client.erl
& $tool -O2 --no-type-specialization --verbose examples/compile/answer.erl examples/compile/client.erl
```

## Abstract format printing

`--print-abstr` (a frontend action) prints each parsed module as the OTP
[abstract format](https://www.erlang.org/doc/apps/erts/absform.html) forms `epp`
would hand a parse transform, one `file:consult/1` term per line, the same terms
`erlc +to_abstr` writes ([transforms](transforms.md)).

## Source printing

`--print-source` (a frontend action, like `--print-ast`) prints each parsed
module as Erlang source; `--print-types` prints the same text with type
annotations. The printer (`print_source`, `expression_source`, `type_source` in
`printing.hpp`; `compiler/src/printing/source_*`) is reusable:

- Forms follow each other in source order, a blank line around each function;
  the `-file` form the preprocessor adds before a module is left out, those
  around included files are kept.
- The text is the parsed syntax: macros are expanded, includes inlined, and
  comments, original spelling and layout are gone. Clauses and block expressions
  (`case`, `if`, `receive`, `try`, `maybe`, `begin`, funs with more than one
  line) take indented lines of four columns; everything else is on one line.
  Parentheses come only from the source's own groups.
- Printed text parses back to the same syntax tree, and printing it again gives
  the same text (CTest `printing_source` over the parseable fixtures).
- `SourceNotes` adds a note to an expression, printed as a trailing `% Text`
  comment after the punctuation of the line where the expression ends, and
  comment lines above a form. Only whole-line expressions carry notes (body
  expressions and a `case`'s scrutinee; one per line, the outermost), so long
  nested expressions stay readable and the text stays Erlang. Patterns and
  guards carry none.

## Options

| Option | Behavior |
|---|---|
| `--emit obj\|llvm-ir\|llvm-bc` | Publish one artifact per module |
| `--artifact-dir DIR` | Artifact root (requires `--emit`) |
| `-o PATH` / `--output PATH` | Link an executable ([linking](executables.md#linking)); conflicts with `--emit` |
| `--linker PATH`, `--runtime-library PATH` | Clang driver and runtime archive for `-o` |
| `--no-cache` | Neither read nor write [build caches](projects.md#build-caches) |
| `--cache-inference-in-dirs PATTERN` | Repeatable: modules in matching directories keep their inference results in the build cache, besides the implicit OTP application directories ([inference cache](projects.md#inference-cache)) |
| `--build-dir DIR` | Where Clause keeps temporary files (below `DIR/tmp`); replaces every selected project target's `build_dir`; positional inputs have none without it ([build directory](projects.md#build-directory)) |
| `--entry MODULE[:FUNCTION[/ARITY]]` | Executable entry function/1 (else function/0; `/0` or `/1` selects one); validated in every compiling mode and adds the `clausev1_start` startup artifact ([executables](executables.md#startup-object)); IR and assembly inspections then leave out what it cannot reach ([export liveness](executables.md#export-liveness)) |
| `--target-triple TRIPLE` | Target machine; `--target` is project target selection |
| `-O0` / `-O2` / `-Os` | Default generic code + LLVM O0 / bounded specialization + LLVM O2 / LLVM Os, no specialization, one section per symbol and linker dead-stripping of unreferenced code and data |
| `--no-type-specialization` | Disable variants regardless of option order |
| `--jobs <n>` | Optimize and emit object modules on `n` threads (default: every hardware thread), each module in its own LLVM context; objects are the same for any count; `--jobs 1`, IR and assembly inspections keep every module in one context |
| `--lto` | Link the modules as bitcode with LLD link-time optimization (Windows MSVC and ELF targets; needs `-o` or a linking project build) ([linking](executables.md#linking)) |
| `--keep-exports` | Keep every export of an executable callable instead of leaving out those it cannot reach; needs `-o`, a linking project build or an IR/assembly inspection ([export liveness](executables.md#export-liveness)) |
| `--shell` | Link the interactive Erlang shell and every library module, keeping every export callable; without `--entry` the executable starts the shell, so `clau --shell -o erl` with no inputs builds a shell over the library alone; needs `-o` or a linking project build ([interactive shell](libraries/library.md#interactive-shell)) |
| `--epmd-executable` | Also link `clause-epmd` (`clause-epmd.exe` on Windows), Clause's epmd program, for the target beside the executable; needs `-o` or a linking project build ([epmd](distribution.md#epmd)) |
| `--distribution` | Link the distribution modules (`clause_dist_start`, `erl_distribution`, `net_kernel`, ...), so that the node start options `--sname` and `--name` start distribution before the entry; automatic when the program calls `net_kernel` or the manifest's `runtime_options` hold `--sname` or `--name` ([node start options](distribution.md#node-start-options)) |
| `--exclude-kernel-service ID` | Do not start the kernel service `ID` (`rex`, `global_name_server`, `global_group`, `kernel_safe_sup`) under `kernel_sup`, nor link its module for it; repeatable; `net_sup` cannot be excluded. This mostly saves processes, not program size: `gen_server` already links `global` and `rpc`, so an excluded service usually stays linked and is only not started. ([kernel_sup](distribution.md#kernel_sup)) |
| `--no-bundled-epmd` | Leave the bundled epmd out of the executable: its startup descriptor lists no epmd extension entry and the `clause_runtime_epmd` archive is not linked; `--epmd bundled` then acts as `none` with one warning ([epmd](distribution.md#epmd)) |
| `--fips=PATH` | Pin the program to FIPS mode with the user-supplied OpenSSL FIPS provider in `PATH` (module and `fipsmodule.cnf`, copied beside the executable); implies `--with-crypto`; a missing or malformed provider fails the build ([FIPS](libraries/crypto.md#fips)) |
| `--with-crypto[=PATH]` | Link the crypto runtime archive and add the library `crypto` module to the batch, for programs that reach `crypto` only through dynamic calls (programs that call it are linked with it anyway); `PATH` is an OpenSSL ≥ 3.1.2 installation or source tree to link instead of the one Clause was built with; needs `-o` or a linking project build ([crypto](libraries/crypto.md#linking-programs)) |
| `-g` | Erlang line tables in objects and linked executables (CodeView/PDB on MSVC targets, a dSYM bundle on Darwin, DWARF elsewhere) ([debugging](debugging.md)) |
| `--print-ir` / `--print-optimized-ir` | Verified IR before/after LLVM passes, with Erlang source lines as comments |
| `--print-asm` | Each module's target assembly after the selected pipeline, every run of machine code commented with the IR instruction and Erlang line it came from ([assembly listings](#assembly-listings)) |
| `--print-types` | Each module as Erlang source annotated with inferred types ([semantic](semantic.md#--print-types)); stops before LLVM |
| `--verbose` | `[pp]`, `[parse]` and `[comp]` phase events on stderr, then the [directory index](projects.md#directory-index) summary `[index] ...` |
| `--print-stage-times` | `[time] <stage> <subject>: <ms> ms` on stderr: `plan` per project manifest (loading it and expanding every selected target's patterns), `preprocess`, `parse` and `transform` (modules with parse transforms) per source file, `compile` per batch (module count, project target), `link` per executable; ` (cached)` follows a stage that reused a [cached](projects.md#build-caches) result. Before a batch's `compile` total come its phases with the same subject: `index`, `calls`, `liveness` (executables and inspections with an entry, with `N of M functions live`: the functions of the batch the [export liveness](executables.md#export-liveness) analysis keeps), `declared-types`, `inference-cache` (with `N of M covered modules reused`, [inference cache](projects.md#inference-cache)), `inference`, `inference-store`, `contracts`, `lower`, `optimize`, `emit` (those that ran; with object output on several `--jobs` threads, `optimize` also moves each module into its own LLVM context and verifies it, and `emit` verifies and emits the modules in parallel). After `inference`: `inference pass N` lines with the pass's work steps out of the inference work budget (`N of BUDGET work steps`) and how it ended (`inputs changed`, `fun results changed`, `settled`, or the final pass after unsettled passes), naming the function running when the budget ran out, then (every pass after the first) `; skipped: N components, W work steps`: components kept from their last walk because nothing they read changed and the work those walks had cost (counted in the pass's work steps), then `; N lattice joins` the pass ran (nested ones counted) with `, costly: C components given term() inputs` when costly recursive components lost their local inputs ([inference](semantic.md#inference)), and then (every pass that gathered local inputs) `; inputs: F functions, S slots changed (kinds)` with each changed input slot's kind of change (`first` from none, `integer bound`, `union member` at the top, `shape`, `deeper` container nesting, `function types`, `term()`) and `N fun reads not final` (fun F/A values that read a summary that later changed), then `; graph: N nodes (+M), W widenings` since the previous pass and `; clean: C of K components (A inputs differ, B callees differ), X changed, T ms (P% of pass), S work steps`: components whose members' inputs and direct callees' summaries equal the previous pass's, those of them whose summaries changed anyway, and the time and work spent on them; then `inference lattice` (no time) with how often each lattice operation ran over all passes (`join` of two members, nested ones counted, `widen`, `meet`, `within`, `subtract`, `truncate`) and how many calls repeated one with the same operands earlier in their pass and in any pass (the answers the graph keeps serve them, and the operations an answer ran nested are not run or counted again), then the joins of other than two members and the container-nesting lookups with those the graph kept the answer of (tracking repeats slows profiled inference by about 7%); then `inference churn` with the time spent gathering inputs and how many local input slots changed once, twice, ... over all passes, and `inference churned <module>:<function>/<arity> #<argument>` (no time) for the 10 most changed slots with their last change's kind and facts before and after it (each cut to 200 characters); then (no time) up to 10 `inference clean-changed <module>:<function>/<arity>` components that were clean but changed, with the pass that first saw it and how often (a dependency other than inputs and direct calls, such as fun F/A); then (no time) `inference facts N` after each pass that gathered inputs: the facts of every summary and local input, their largest and mean tree size (nodes counted once per path), the widest union, how many reach the container depth, union member and tuple/map element budgets, the summaries with the most (32) function types and the dependent facts; then `inference largest` with the largest fact of each of the 3 components that took longest (cut to 200 characters); then `inference slowest <module>:<function>/<arity>` for the 10 functions (recursive groups name one member `and N more`) that took longest over all passes, with their work steps and that work's share of the budget of the passes that ran them (`877450 work steps, 43.9% of 10 passes of 200000 budget`), `widened to term()` when a budget widened one of their facts, and the lattice joins their walks ran and the graph nodes they created; then `inference costliest <module>:<function>/<arity>` for the 10 functions of at least 10 ms that took longest per work step, with that time in microseconds, their work steps, lattice joins (and joins per work step) and nodes created; then `inference rounds <module>:<function>/<arity> and N more` for the 10 slowest recursive groups: solves over all passes, rounds run against the per-solve cap (8 + 4 per member), solves that reached the cap or spent their eighth of the pass budget (every member widened to `term()`), solves that gave up at once because an earlier pass did (`remembered`) or ended with the pass budget spent, member walks (and those skipped because nothing they read changed, and those replayed: a later solve took the member's last walk again because nothing it read changed) and the share of walks and replays that changed a summary (grown, function-type inputs changed, or flipped back to one of the member's last 4 summaries), and the members changed per round of the last solve in ten groups of rounds, then `; N solves repeated the previous fixed point, M reached it after R rounds in total`: solves that ended on the summaries the previous pass ended with, and solves that reached them before converging, with the rounds that took (what starting from them would skip). A cached compile prints no phases |
| `--asn1-option OPTION`, `--asn1-outdir DIR`, `--generate-asn1` | Compile `.asn`/`.asn1`/`.set.asn` inputs into `Module.erl` and `Module.hrl` with an asn1ct option (repeatable), into `DIR` (joins the include path), or only generate them ([ASN.1](asn1.md#inputs)) |
| `--parse-transform MODULE`, `--transform-path DIR` | Repeatable: apply a parse transform to every module before its own `-compile` ones; look for precompiled transform `.beam` files in `DIR` ([transform options](transforms.md#options)) |
| `--erl PATH\|none` | Host Erlang/OTP 29 `erl` for parse transforms (default: `erl` on `PATH`, then on Windows `%ProgramFiles%\Erlang OTP\bin\erl.exe`). Transforms run in Clause's [transform host](transforms.md#transform-host) by default; the host `erl` runs only chains the transform host cannot, or with `--erl PATH` every chain that is not all library transforms; `none` never runs host OTP code ([host OTP](transforms.md#host-otp)) |
| `--print-env` | Print the resolved compile environment as TOML on stdout and exit without processing sources ([environment report](#environment-report)) |
| `--print-inputs` | Preprocess and parse the inputs, add the modules they name as compilation does, then list every source of the batch on stdout and stop before compilation ([projects](projects.md#cli-and-target-selection)) |

- Without `--emit`, compilation verifies objects in memory and writes nothing
  outside the [build directory](projects.md#build-directory).
- Positional inputs form one batch; each project target is its own batch.
- Artifact roots: `build/aot` (positional) or `build/aot/<hex-target>` under the
  manifest directory. Explicit roots are invocation-relative.
- Names are reversible hex: `answer` → `clausev1_616e73776572__0.obj` (`.o` for
  ELF/Mach-O, `.ll`, `.bc`); the startup object is `clausev1_start.obj`.
- All batches compile and stage before publication. Failures publish nothing and
  keep earlier outputs; replacement is atomic per file, not per batch.
- `--emit` conflicts with `-o`; compilation switches conflict with frontend-only
  actions and `--new-project`. `--print-types` rejects target/optimization
  options.
- IR snapshots are LLVM assembly; multiple snapshots are separated by escaped
  comment headers and are not one parseable module. Use `--emit llvm-ir` for
  tool input. Source-line comments show original text (unexpanded macros) and
  survive optimization through debug locations.

## Assembly listings

`--print-asm` runs the selected pipeline (as `--print-optimized-ir` does), then
prints each input module's assembly from the same target machine that writes
objects, one module at a time. Comments use the target's marker (`#` on x86,
`//` on AArch64 ELF, `;` on Apple, `@` on ARM):

```
# erlang answer.erl:3: value() -> 42.
#     ir store i64 687, ptr %frame.slots, align 8
	movq	$687, 32(%r15,%r12,8)
#     ir br i1 %4, label %return.inline, label %return.service
```

- An `ir` comment opens each run of instructions selected from one IR
  instruction, spelled as `--print-optimized-ir` prints it (same value
  numbering, `switch` folded onto one line, no `!dbg`). Code moved or merged
  across instructions repeats or skips comments as the line table says.
- An `erlang` comment names the physical file, line and text, like IR source
  comments, when the line changes within a function. Instructions lowering
  located nowhere (wrappers, frame setup) have none.
- The listing compiles a copy whose line table numbers IR instructions instead
  of Erlang lines; that line table's directives, debug sections and labels are
  left out. Reassembled, it gives the object `--emit obj` writes.
- With other inspections, each module prints `before`, `after` and `assembly` in
  turn, each after a header (`stage=assembly`). Like IR inspection it rejects
  `--emit`, `--artifact-dir`, `--output` and `--print-types`. x86 listings use
  AT&T syntax.
- With `--entry`, IR and assembly inspections leave out the functions the entry
  cannot reach, as the executable does (`--keep-exports` keeps them).

## Environment report

`--print-env` validates the whole command line (conflicts, readable positional
inputs, project planning), then prints what that command would use as one TOML
document on stdout, exits 0 and reads no source. Paths are absolute, with `/`.

```toml
# clau compile environment (--print-env)
command = ["clau", "--print-env", "-O2", "-o", "app", "main.erl"]  # as given
actions = ["link"]          # see below
working_directory = "/work"

[[targets]]                 # one per selected project target; one for positional inputs
name = "app"                # project targets only
project = "/work/project.toml"
sources = ["/work/src/main.erl"]           # globs and search paths resolved
library_directory = "/clau/library"     # application dirs, searched before source_search_paths
build_dir = "/work/build"   # "" for positional inputs without --build-dir
entry = "main:main"         # or "auto" when linking without --entry
output = "/work/app"        # linking only: final name (".exe" on Windows)
linker = "/usr/bin/clang++" # linking only; "" when none is found
runtime_library = "/clau/lib/libclause_runtime.a"

[targets.options]           # manifest option names
source_search_paths = []    # directories, patterns expanded
include_dirs = []           # search order, patterns expanded
defines = []
applications = { "stdlib" = "/otp/lib/stdlib" }  # last mapping wins
application_include_dirs = ["include"]           # relative to each source's application
enabled_features = ["maybe_expr"]                # OTP defaults plus changes

[targets.backend]
target_triple = "x86_64-unknown-linux-gnu"  # host when not given
optimization = "O2"
type_specialization = true  # O2 without --no-type-specialization
debug_info = false
lto = false
keep_exports = false        # --keep-exports or the project option
shell = false               # --shell or the project option
epmd_executable = false     # --epmd-executable or the project option
bundled_epmd = true         # false with --no-bundled-epmd or the project option
runtime_options = []        # the project option, built into the executable
distribution = false        # --distribution or the project option
exclude_kernel_services = [] # --exclude-kernel-service or the project option
emit = "none"               # or obj, llvm-ir, llvm-bc
artifact_dir = "/work/build/aot"
```

(Arrays print one item per line.) `actions` lists the frontend actions
(`print-pp`, `parse-check`, `print-ast`, `print-source`, `print-abstr`, else
`preprocess-check`; `print-inputs` alone replaces them), else the inspections
(`print-types`, `print-ir`, `print-optimized-ir`, `print-asm`), else `emit`,
`link` (`-o`) or `compile`. In a project build, targets with an `output` link
too. Modules found later by name (through `source_search_paths` or the library)
are not listed: finding them needs parsing (`--print-inputs` does that).
`--print-env` cannot be combined with `--new-project`.

## Compile cache

A batch with a build directory (every project target, positional inputs with
`--build-dir`) keeps its compile outcome in the
[build cache](projects.md#build-caches): the diagnostics in order, failure, and,
when an executable or `--emit` needs them, the objects (or bitcode) of every
module and the startup module. A later build of the same batch with the same
options replays the diagnostics and links or publishes the kept objects exactly
like fresh ones; `--print-stage-times` then shows
`[time] compile ... (cached)`. `--print-ir`, `--print-optimized-ir`,
`--print-asm` and `--print-types` always recompute, and `--no-cache` neither
reads nor writes.

- **Reuse unit: the whole batch.** Analysis, type inference, specialization
  budgets (per target), export liveness and the startup module span every
  module, so one module's object depends on facts of others (callee types,
  records, behaviours, which functions stay live). Those facts have no canonical
  form to hash per module today, so a per-module key could not be proven sound;
  any change to any module of the batch recompiles the batch. Inference results
  alone are kept per module for covered library directories
  ([inference cache](projects.md#inference-cache)), so such a recompile reuses
  them.
- **Key.** The `clau` version and executable identity; every input's path and
  fingerprint (each file the frontend read for it, path and bytes, in order: the
  source, its includes and `include_lib` files, and the reply of its parse
  transforms; the preprocessing options; the generated text of placeholders),
  predefined forms and escript status; the resolved triple, optimization level,
  `--emit`, `--no-type-specialization`, `-g`, `--lto`, `--keep-exports`, whether
  an executable is linked, the entry selection and the project target. Entries
  of one target with other options are kept side by side.
- **Runtime options.** The manifest's `runtime_options` words are embedded in
  the startup module alone, so they are not in the key. The key holds only what
  they change in the batch: whether they name the node (`--sname`, `--name`: a
  node keeps every export) and the carriers of `--proto-dist` (their modules
  join the batch). The outcome keeps the startup module's recipe (the module
  names, the entry, the linked extensions and the option words); a replay whose
  option words differ builds the startup module again from the recipe, in the
  batch's output kind, and takes every other output as kept. Two builds that
  differ only in such words therefore compile once
  (`[cache] hit compile` under `--verbose`); a recipe that cannot be built again
  makes the replay a miss.
- **Storage.** Each output is a part of its own, so an object larger than the
  store's inline limit becomes a content-addressed blob file, shared when two
  option sets produce identical objects.

## Backend

- One LLVM context and target machine per batch. Host triple uses host CPU and
  features; foreign triples use the generic CPU. PIC, small code model.
- Backends: X86, ARM, AArch64 (intersection with the SDK). Unknown or missing
  backends fail; there is no host fallback.
- Verification runs before and after optimization; it checks IR validity, not
  Erlang correctness.
- Budgets per target: 16,384 modules, 1,500,000 AST nodes per module, 16,000,000
  per batch. Serialized output: 64 MiB per module, 256 MiB per batch. Exceeding
  a budget is an ordinary resource diagnostic.

## LLVM SDK

Stable LLVM **23.1.x**, minimum 23.1.1. LLVM is a host dependency: architecture,
C++ standard library and Windows CRT must match the compiler tool. Project code
keeps exceptions/RTTI; no exception may unwind through LLVM. The runtime never
uses LLVM.

- Discovery searches standard prefixes (`/usr`, `/usr/local`, `/opt/homebrew`,
  `/opt/local`, `/opt/llvm`, Linuxbrew, `/Library/Developer/Toolchains`, Program
  Files on Windows), including versioned layouts. Build trees are rejected.
- `LLVM_DIR` selects an SDK explicitly; invalid selections fail without
  fallback.
- If none is found, CMake downloads the pinned **23.1.2** archive (SHA-256
  checked) into `thirdparty/` for Windows x64/ARM64, Linux x64/ARM64 or macOS
  ARM64. `CLAUSE_DOWNLOAD_LLVM=OFF` disables downloads.
- A configure-time link probe checks ABI compatibility.

Reference Windows x64 setup: host clang-cl 23.1.2 in
`C:/Program Files/LLVM/bin`, SDK
`thirdparty/clang+llvm-23.1.2-x86_64-pc-windows-msvc`, Visual Studio 18 x64
tools, Windows SDK 10.0.26100.0, Ninja, `/MT`, `_ITERATOR_DEBUG_LEVEL=0`.
Automatic selection applies the `/MT` and iterator settings; an explicit
`LLVM_DIR` does not, and the link probe then fails.

## PCRE2

The runtime's `re` builtins use PCRE2 **10.47**, the release OTP 29 bundles
(`erts/emulator/pcre/vendor.info`), so pattern syntax, options and captures
behave as OTP's: 8-bit code units, Unicode support, no JIT, stock `pcre2_match`
(OTP's yielding patch is not carried over). PCRE2 is BSD-3-Clause licensed with
the PCRE2 exception for compiled binaries; no PCRE2 file is committed. CMake
(`cmake/Pcre2Dependencies.cmake`) resolves it in this order:

1. `-DCLAUSE_PCRE2_ROOT=<source directory>` takes precedence (no download); the
   version in its `configure.ac` must be 10.47.
2. An installed PCRE2 of at least 10.47 (`CLAUSE_PCRE2_SYSTEM=ON`, the default):
   the CMake package (`find_package(pcre2 CONFIG COMPONENTS 8BIT)`, static
   libraries preferred), else pkg-config `libpcre2-8`, a static `libpcre2-8.a`
   preferred over the shared library.
3. The pinned release, downloaded into `thirdparty/pcre2-10.47` and verified
   (`pcre2-10.47.tar.bz2`, SHA-256
   `47fe8c99461250d42f89e6e8fdaeba9da057855d06eb7fc08d9ca03fd08d7bc7`);
   `-DCLAUSE_DOWNLOAD_PCRE2=OFF` disables the download.

A source directory (1 or 3) builds the object library `clause_pcre2` from the
listed `.c` files with the distributed `config.h.generic`, `pcre2.h.generic` and
`pcre2_chartables.c.dist` copied into the build tree (no generation step, no
project warning flags, outside clang-tidy and Lizard), and its objects are added
to `clause_runtime` itself: the archive is self-contained and every consumer
(`clau` links, nested test programs, `runtime_link`, `examples/compile`) gets
PCRE2 with it. An installed library instead becomes an extra linker input
recorded in `clause_runtime.link` beside the archive (one input per line), which
`clau` adds to every link; a shared library makes the executables depend on it
at run time. Per platform: Windows uses the download (no system PCRE2 is
searched for in practice); Linux and macOS use an installed PCRE2 10.47 or newer
when present, else the download. PCRE2 is always linked into the runtime, also
into programs that never call `re`.

## zlib

The runtime's zlib module and compressed external terms use zlib **1.3.2**, the
release OTP 29 bundles (`erts/emulator/zlib/vendor.info`), so compressed bytes
equal OTP's. CMake compiles its library sources (`cmake/ZlibDependencies.cmake`,
`clause_add_runtime_zlib`) into the object library `clause_runtime_zlib`, whose
objects join `clause_runtime` as PCRE2's do;
`-DCLAUSE_RUNTIME_ZLIB_ROOT=<source directory>` takes precedence, otherwise the
release is downloaded into `thirdparty/zlib-1.3.2` and verified (SHA-256
`bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16`) on every
host. zlib's license is the zlib license. The compiler's LLVM keeps its own
zlib; the two never meet in one binary.

## zstd

The runtime's zstd module uses zstd **1.5.7**, the release OTP 29 bundles
(`erts/emulator/zstd/vendor.info`), so frames equal OTP's. CMake compiles its
library sources (common, compress, decompress; single-threaded, without the
assembly decoder; `cmake/ZstdDependencies.cmake`, `clause_add_runtime_zstd`)
into the object library `clause_runtime_zstd`, whose objects join
`clause_runtime` as zlib's do; `-DCLAUSE_RUNTIME_ZSTD_ROOT=<source directory>`
takes precedence, otherwise the release is downloaded into
`thirdparty/zstd-1.5.7` and verified (SHA-256
`eb33e51f49a15e023950cd7825ca74a4a2b43db8354825ac24fc1b7ee09e6fa3`), the same
archive the Windows LLVM build uses. zstd's license is BSD-3-Clause (or
GPL-2.0).

## OpenSSL

The runtime's `crypto` builtins use OpenSSL's libcrypto, pinned 4.1.0, any release from 3.1.2 (the latest with a
FIPS-validated provider) accepted, in a separate `clause_runtime_crypto` archive that only programs calling `crypto`
link. Where it comes from, how Clause and `clau` build it from source, linking (`--with-crypto[=PATH]`) and FIPS
mode (`--fips=PATH`) are described in [crypto](libraries/crypto.md).

Other prerequisites: CMake ≥ 3.28, a C++23 compiler, Boost ≥ 1.90, toml++ 3.4.0
and the quality tools. OTP is needed only for opt-in audits and fixture
regeneration.
