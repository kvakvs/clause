# Architecture

**Update rule:** keep this file to architecture only: the sections of the project, what connects
where, which section owns what, and a one-line note of each section's public API. No module,
function, file, tuning or plan-history detail (that belongs in `files.md`, `docs/`, plan files and
`00-finished.md`). Edit in place, keep each bullet to 1-3 lines, compact when it grows.

Open work in `11-plan.md`, `20-opt.md`, `21-lib.md`; file locations in `files.md`.

## Overview

C++23, CMake, warnings as errors, project-internal APIs. One repository, three products sharing one
ABI:

```
 .erl/.hrl/.asn/.app ──► clau (compiler/) ──► LLVM objects ──► link ──► executable
                          │   ▲                                  ▲
                          │   └── library/ sources (on demand)   │
                          └── abi/include ◄──────────────────────┴── clause_runtime (runtime/)
                                                                      + extension archives
```

- `compiler/` → `clau`: frontend, driver/projects/caches, semantic analysis, type inference, LLVM
  lowering, backend, linking, ASN.1 compiler. Links LLVM.
- `abi/include` → generated-code ABI shared by compiler and runtime: frame/module/startup
  descriptors, literal encoding, builtin catalog, versioned `CLAUSE_*_v1` entry points.
- `runtime/` → `clause_runtime`, LLVM-free static archive, plus optional extension archives
  (`clause_runtime_crypto`, `clause_runtime_ssl`) linked only when a program needs them.
- `library/` → Clause's reimplementation of OTP applications (erts, kernel, stdlib, crypto, ssl,
  public_key, asn1, syntax_tools, mnesia, ...) as Erlang sources; their C++ halves live in the runtime as
  builtins.
- `tests/` black-box CLI/executable tests with owned OTP-generated goldens; build and test need no
  OTP (`docs/validation.md`). `references/otp` is a transient reference checkout only.
- Stages exchange owned in-memory data; public interchange formats and stage readers are reserved
  directories only.

## 1. Compiler (`clau`)

Pipeline: source → preprocessor → parser → driver batch → semantic → inference → lowering → LLVM
backend → linking. Public API: the `clau` CLI (positional files or project manifests, `--print-*`
stage outputs, `--shell`, `--generate-asn1`), see `README.md` and `docs/compile.md`.

- **Frontend**: owns source buffers, lexing, preprocessing (macros, includes, conditionals) and
  parsing into owned AST arenas; source printing round-trips the AST. API: parser session → AST,
  `print_source`.
- **Parse transforms**: AST ↔ abstract-format terms (ETF). Transforms run in a Clause-built
  transform host (the library linked by `clau --shell`, cached per identity) that interprets
  project transform sources/`.beam`s; external `erl` is the fallback.
- **Driver / projects**: owns batches of targets, input closure (referenced modules pulled from
  the library directory, then project search paths), entry selection, predefined forms, generated
  `clause_applications` from `.app` resources, staged output publication and the SQLite cache
  (transform replies, compile results, inference results).
- **Semantic analysis**: binding/call resolution, guards, funs, records, liveness, behaviour checks.
  Produces per-module summaries consumed by inference and lowering.
- **Type inference**: implementation facts separate from declared specs; feeds specialization and
  inline fast paths in lowering.
- **Lowering (`codegen/`)**: AST + summaries → LLVM IR in the frame-based execution model
  (`docs/execution-model.md`). Calls into the runtime only through services declared in
  `codegen/runtime_symbols.hpp`, mangled per target (`mangling.hpp`). At O2 lowering itself inlines
  known funs, `lists`/`maps:fold` loops of them and small local functions calling only such leaves
  (budgeted per function): LLVM cannot inline across frame transfers. Matches of tuples/cons cells
  built in the same function read the built words, and unread cells are dropped (OPT1.13). Float
  loops (`<f>.float` variants taking raw doubles) are planned per module before any function is
  lowered, so calls between its functions pass doubles in registers (OPT1.11).
- **Backend**: LLVM optimization and emission (objects, asm, IR, debug info), parallel per module.
  Before the pipeline, term-word loads get the `term` TBAA tag (state/frame/binary tags come from
  lowering); atom/literal/fun cache reads are invariant loads, so their claim checks merge (OPT1.10).
  Emits a startup module handing a `StartupDescriptor` (module list + needed runtime extensions)
  to the runtime. Its `StartupRequest` with the module names is the module's whole recipe: the
  compile cache keeps it and a replayed batch whose runtime option words differ rebuilds only that
  module (`codegen::startup_output`, OPT4.10).
- **Linking**: drives Clang to link objects with the runtime archive, extension archives and their
  system libraries (OpenSSL found or built and cached).
- **ASN.1**: compiles ASN.1 specs into Erlang modules + `.hrl` that join the batch; the library's
  own specs are generated at build time into a second library root. Encoding/decoding itself is a
  runtime builtin driven by a schema term.

## 2. Runtime (`clause_runtime`)

Public API: ABI entry points called by generated code (`CLAUSE_main_v1`, enter/tail/return,
builtin and service calls), `RuntimeOptions` + `RuntimeExtension` for extension archives, the
`Term` model for C++ builtins. Owns everything below; never depends on LLVM or the compiler.

- **Execution**: per-process stack of frames, reduction-counted slices, first-error channel for
  Erlang errors vs infrastructure failures; startup parses runtime options and runs the entry.
  A raise records raw frames; the stack term is built when taken. A `try` without a stack variable
  takes the exception with `CLAUSE_caught_v1` (no term, frames kept in the context) and re-raises
  with `CLAUSE_rethrow_v1` (OPT4.4). The process dictionary keeps a hash index from 16 entries
  (OPT4.5). Builtins that build a small result from words bump it off the heap block or the newest
  fragment (`TermAccess::bump_tuple`/`bump_list`, `builtins/portions.hpp`), as generated code
  allocates; the reservation is the fallback.
- **Code server**: registered modules, exports, builtins, literal heaps, atom caches, interpreted
  modules (from `clause_interp`).
- **Terms**: one-word tagged terms (ERTS-like), all Erlang kinds, term order and printing. Pids, ports and
  references of other nodes are `ExternalIdentityCell`s (node atom traced last); this node's name and
  creation are process-wide (`detail::this_node_*`, plan 30 DIST1); `erlang:setnode/2` sets them and the
  executor's `node_owner_` (net_kernel) clears them when it ends (DIST2a, `docs/distribution.md#this-node`).
  The executor's `ConnectionTable` holds other nodes' entries and node status subscriptions (DIST2b,
  `scheduler/connections.cpp`): a controller's end takes its connection down, net_kernel's end kills the
  controllers and the name goes after the last one. Each entry holds its `monitor_node` monitors; an idle
  one auto-connects through net_kernel (DIST2c); a passive monitor continues in `kernel/clause_dist.erl`, which asks net_kernel.
  An up entry's `DataPath` (DIST2d) holds the output queue, input handler, `get_size` and counts; the `dist_ctrl_*`
  builtins (`builtins/erlang/connections.cpp`) reach it through `Executor::with_connections`.
- **epmd** (DIST3a): `runtime/src/epmd/` is a Boost.Asio epmd server (`registry` names, `requests` OTP's
  replies and checks, `server` listeners and connections) in the `clause_epmd_server` object library, run by
  the foreground `clause-epmd` and carried by `clause_runtime`. The bundled epmd (DIST3b, `epmd/bundled`) runs
  it on a thread of its own owned by the executor; `kernel/erl_epmd.erl` (client and registration server)
  asks `clause_dist:start_epmd/0` when a registration finds no epmd, under `--epmd bundled|none`.
  `clau --epmd-executable` (DIST3c) links `clause-epmd` (with `-daemon`, `-names`, `-kill`) for the target from
  the `clause_epmd_program` archive beside the runtime and publishes it beside the executable as a link companion.
  The bundled epmd lives in `clause_runtime_epmd` behind the startup extension entry `CLAUSE_epmd_extension_v1`
  (DIST3d; `--no-bundled-epmd` leaves both out, the executor creates it from `RuntimeExtension::bundled_epmd`);
  `--epmd external` finds `clause-epmd`/`epmd` in Erlang (`clause_dist`) and starts it detached.
- **Node start options** (DIST4a1): `startup/options.cpp` keeps `--sname`, `--setcookie`, ..., `--epmd` and
  `--env APP KEY VALUE` as init flags under OTP's names (`ProgramArguments::flags`, `init:get_argument/1`);
  `application_controller` reads `--env` from them as OTP's `get_cmd_env` reads `-App Key Value`, and
  distribution (DIST4b) reads the node flags as OTP's `net_kernel` does.
- **Node mode** (DIST10a): `--node` (`ProgramArguments::node`) makes `options.cpp` read the rest of the command line
  as erl's words (the args-file word loop `apply_erl_words`; `-s`/`-run` become `ProgramArguments::start`).
  `startup.cpp` detaches for `-detached` before the runtime starts (`startup/detach_{posix,windows}.cpp`: double fork,
  or a marked restart of the program), then boots `clause_dist_start:boot(clause_dist_start, node, [Instructions])`:
  `node/1` runs OTP init's start instructions and waits until the node halts. Standard output and error are binary
  on Windows since then (`untranslated_output`).
- **Starting distribution** (DIST4b1a): Erlang only. `net_kernel:start/1,2` starts `erl_distribution`'s `net_sup`
  unlinked (`erl_epmd`, `net_kernel`); `net_kernel`'s init names the node from the carrier's `listen/2`
  (`inet_tcp_dist`, epmd registration) with `erlang:setnode/2`, and its end takes the name (DIST2a).
  `--sname`/`--name` (DIST4b1b): `startup.cpp` starts `clause_dist_start:boot(M, F, Args)` as the main process,
  which starts `net_sup` then applies the entry; `clau` links it on demand (`--distribution`, `net_kernel` callers)
  and liveness roots it only in a node (CLAU12c: `--distribution`/manifest, or a `net_kernel:start/1,2` call), which
  keeps every export. Cookies (DIST4b1c): `auth` under `net_sup`; the `erlang` cookie builtins
  (`builtins/erlang/node.cpp`) trap to `auth` while the node is alive (builtin continuations). `kernel_sup`
  (DIST4b1d): `clause_kernel:ensure_started/0` at the first use of `rex`, `global`, `global_group` or distribution
  starts it under a keeper that halts the program when it ends; `net_sup` is its static child, `net_sup_dynamic`
  the child `net_kernel:start/1,2` adds.
- **Connections** (DIST4b2a): Erlang over the runtime's process-controller interface. `net_kernel` runs the
  carriers' acceptors and a ticker, keeps pending/up entries by node and their supervisors; `inet_tcp_dist`'s
  `setup/5`/`accept_connection/5` spawn a supervisor running `dist_util`'s handshake, which calls `setnode/3` with
  the carrier's controller process (socket owner: handshake requests, then `dist_ctrl_*` data and ticks) and then
  ticks the connection. `erlang:disconnect_node/1` continues in `net_kernel:disconnect/1` while alive.
  `inet6_tcp_dist` is the same carrier over IPv6, through `inet_tcp_dist`'s `gen_*` functions (DIST4b2c).
  The controller is `clause_dist_controller`, over a transport map (gen_tcp or ssl); `inet_tls_dist`/`inet6_tls_dist`
  (`library/ssl`, DIST12a) listen and look up through `inet_tcp_dist`'s `fam_listen/4`/`fam_setup/4`, run the TLS
  handshake first (4-byte packets inside TLS, as OTP's) and add `ssl_dist_sup` to `net_sup` (`childspecs/0`).
  Messages to other nodes (`builtins/erlang/dist_messages.cpp`, DIST4b3a): the send builtins encode a pass-through
  packet onto the connection's output queue (`Executor::dist_output`, auto-connecting an idle one), and
  `dist_ctrl_put_data/2` decodes packets and delivers them, or kills the controller with OTP's report.
  Process monitors between nodes (`scheduler/remote_monitors.cpp`, DIST4b3b1): each side's `Signals` entry names the
  other node's atom in place of a pid; the connection's `ProcessMonitors` keep the other side's identities in the
  external format, so a watcher's or target's end, `demonitor` and the connection's end (`take_down`) find them.
  Links between nodes (`scheduler/remote_links.cpp`, DIST5a) work the same way: `Signals` links hold the node's atom
  once, the connection's `RemoteLinks` the other pids with OTP's unlink id state; exit signals from another node
  reach their targets as `PortEvent::remote` events, so they wait for a target running on another worker.
  Another node's group leader is a buffer in `Signals` (DIST5b1). Spawns across nodes (`scheduler/remote_spawns.cpp`,
  `builtins/erlang/dist_spawns.cpp`, DIST5b2): pending requests in `Executor::spawn_requests_` until SPAWN_REPLY; a
  served request's child is published by `launch_requested` under the lock, after its link, monitor and reply; the
  blocking spawns continue in Erlang (`clause_dist_spawn:spawn/5`, a builtin continuation). Local funs travel as
  `NEW_FUN_EXT` (DIST5d): each `FunDefinition` keeps its wire identity (new uniq = MD5 of the module name, old uniq,
  old index), and decoding finds the program's fun or a foreign one the code server keeps (`CodeServer::decoded_fun`),
  which encodes again unchanged and fails when called.
  `global` (DIST8a) runs OTP's protocol 8 between `global_name_server`s with its locker in
  `clause_global_locker`; `global_group` (DIST8b) limits it to this node's group through `group_nodeup`. `pg`'s
  scopes (`data_publisher`, DIST9) discover their namesakes on connected nodes and exchange members as OTP's.
- **Memory / GC**: per-process generational heaps, copying collector at safepoints, message and
  persistent-term copies, off-heap binaries (`docs/runtime-heap.md`).
- **Scheduler**: multi-worker executor with run queues, handed-over wakes and stealing, mailboxes,
  timers, signals, links/monitors (`docs/processes.md`).
- **Ports / I/O**: port table and drivers (fd, spawn, file, sockets) over one reactor thread
  (`docs/ports.md`).
- **ETS and match specs**: shared tables and compiled match programs.
- **Builtins**: the ABI builtin catalog shared with the compiler; C++ implementations of library
  functions grouped by OTP module family; long builtins yield in portions (`docs/builtins.md`).
- **Extensions**: crypto (OpenSSL libcrypto) and ssl engine (libssl) archives register their
  builtin families at startup when the startup descriptor lists them.

## 3. Library (`library/`, `docs/libraries/library.md`)

Public API: OTP 29-documented functions of each provided application, with OTP's observable
behavior (`docs/differences.md` lists gaps).

- **Ownership split**: C++ builtins (runtime) for data-heavy and hot code; Erlang for fun-taking
  functions, process protocols (behaviours, servers) and glue. Private `clause_*` modules bind the
  C++ halves to the public Erlang APIs.
- **Connection to compiler**: `clau` carries the library catalog (provided vs reserved-missing
  modules); library modules join a batch only when referenced; `erlang.erl` is generated from its
  inventory; application resources pull in their start modules and dependent applications, and (MIM6) the start
  modules of library applications reached only as dependencies (discovery's `add_library_starts`).
- **Applications**: erts and kernel (processes, files, networking, code, applications), stdlib
  (text, collections, behaviours, logging, ETS-based structures, front-end tools: scanner, parser,
  linter, evaluator, module interpreter, `compile`), syntax_tools, crypto, public_key + asn1, ssl
  (one Erlang process per connection over the libssl engine extension; the `{handshake, hello}` pause
  reads the peer's hello before libssl does; libssl callbacks queue secrets/KeyUpdates/renegotiations as engine
  events the process takes after each step; TLS 1.2 sessions live in Erlang caches (`ssl_manager`, one per
  listener) as libssl DER, a server's ClientHello callback pausing for the lookup; TLS 1.3 client tickets in
  `tls_client_ticket_store`, stateful server tickets in the engine context; early data read before the handshake
  goes on, binder sets for anti_replay; sni_hosts/sni_fun pause the ClientHello and switch the server context;
  key_update_at/renegotiate_at counted in the connection's send path; CRL status checks in the verify fun over
  crl_cache modules; PSK keys from user_lookup_fun after the engine scans the peer's plaintext handshake), mnesia
  (MIM1A: RAM schema, dirty access and indexes over ets tables owned by `mnesia_monitor`, schema changes
  serialized there; `mnesia_gvar` keeps OTP's `{Tab, Item}` rows, so `table_info`/`schema/1` list OTP's items;
  MIM1B: transactions run in the caller over a store ets owned by `mnesia_tm`, which commits; `mnesia_locker` queues
  older/refuses younger; schema changes are schema transactions in a spawned coordinator; MIM1C: the coordinator takes
  OTP's locks and checks (`clause_mnesia_change`, transform functions too), `mnesia_monitor` applies the changes;
  MIM1D: disc schema in OTP's files and terms (`clause_mnesia_disc`: schema.DAT dets, LATEST.LOG of #commit{},
  DCD/DCL disk_logs, disc_only tables and their indexes as dets), commits log before applying, dumps and schema
  changes both run in `mnesia_monitor`; `clause_mnesia_db` sends table access to ets or dets; MIM1E: `mnesia_subscr`
  keeps subscriptions in OTP's gvar rows and `commit_work` entries, the events are sent where they happen: table events
  in record updates of dirty writes and commits, schema events as `mnesia_monitor` applies changes, activity events at
  commit; text files, `table/1,2` qlc handles and the `info/0` report in their own modules; MIM1F: a process per
  checkpoint owns ets retainers, updates retain old records first, backups are table now + retainer; restore is a
  schema transaction applied in `mnesia_monitor`; fallbacks are copied backups installed by the disc start; MIM1G:
  fragments are tables Tab_fragN reached through the `mnesia_frag` access module, `{Tab, frag_hash}` gvar row; MIM1H1:
  the directory's files are OTP's (decision log with the tid serial in `mnesia_decision`), so OTP and Clause nodes take
  turns on one directory; MIM1H2: schema transactions are logged with OTP's `{op, ...}` tuples (`clause_mnesia_ops`) and
  replayed in log order; MIM1H3: OTP's kernel_sup children and names, peers' rpc queries answered by OTP-named
  thin modules (`mnesia_lib`, `mnesia_schema`, `mnesia_controller`) and the `mnesia_rpc` server; MIM1H4: monitors
  negotiate and link (`clause_mnesia_connect`), `clause_mnesia_recover` keeps `recover_nodes`, serials and downs;
  MIM1H5: schema merges (`clause_mnesia_merge`) lock the schema on every node through the lockers' raw requests and
  commit OTP's merge ops with OTP's asym_trans messages (`clause_mnesia_commit`: coordinator in the transaction,
  participant spawned by `mnesia_tm`); `{Tab, active_replicas}` drives where_to_read/write/commit, controllers adopt
  each other's tables; MIM1H6: dirty reads of a table held elsewhere are `mnesia:dirty_rpc` applies through the
  holder's `mnesia_rpc`, dirty writes OTP's `sync_dirty`/`async_dirty` commits to its `mnesia_tm` (alias replies);
  MIM1H7: locks go to the lock manager of the node keeping them as OTP's raw requests (grants carry records), the store's
  `{nodes, N}` entries drive `simple_commit`/`release_tid`/`sync_release_tid` and `do_abort` on a dead transaction;
  MIM1H8: commits over nodes in `clause_mnesia_commit` (one `#commit{}` per node, sym_trans/sync_sym_trans voted and
  applied by the participant's `mnesia_tm`, asym_trans for mixed placements, majority and every schema change through
  a participant process in `clause_mnesia_participant`), outcomes kept in `mnesia_recover` for `what_happened`;
  MIM1H9: OTP's table transfer in `clause_mnesia_loader` (controller-started senders, receivers filling a
  monitor-owned ets before the copy commits or at start after a merge), move = add + sync_trans + del;
  MIM1H10a: disc nodes: create_schema over nodes via OTP's fallback receivers (clause_mnesia_backup, mnesia_bup),
  shared replicas wait after the start's log replay and the controller loads each as decided after the merge
  (active elsewhere, own disc by down records, ram_only, or i_have_tab later); asym commits logged under #decision
  with im_certain bookkeeping in clause_mnesia_recover; MIM1H10b: master nodes in clause_mnesia_loader:source/1
  (local_master, masters only, wait), force_load via the controller, no_majority in the locker's write locks,
  im_certain announced at committed (recover {certain, D}); MIM1H10c: orphans in clause_mnesia_loader:orphans/1,
  adopted through the late loader (controller handle_info maybe_async_late_disc_load, disc_load_intents filter);
  MIM1H11a: checkpoints over nodes in clause_mnesia_checkpoint (OTP's #checkpoint_args{} via mnesia_tm:
  prepare_checkpoint and mnesia_checkpoint call/cast; joined by the loader's sender, left on mnesia_down in recover
  and on drop_replica), remote retainers backed up through mnesia_log:tab_copier (clause_mnesia_backup);
  MIM1H11b: global fallbacks relayed to receivers (relay_start/relay/relay_end), global uninstall via
  local_uninstall_fallback; restore records read in the change's prepare and sent per node (ops:restore_items,
  commit:schema/5), participants apply restore ops before records; MIM1H12: fragment moves read remote
  fragments (mnesia_frag:frag_records) and apply locally only, pools lose a deleted schema node (change);
  SNMP row index per table kept by updates).
  Distribution and tracing
  answer as a non-alive node.
