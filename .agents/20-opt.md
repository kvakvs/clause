# Optimization Candidates from the OTP T2-Full JIT Work

This file lists optimizations taken from Lukas Larsson's (garazdawi) **T2-Full** optimizing-tier
work for BeamAsm, restated for Clause's ahead-of-time LLVM code generation. The plans are planning
input only; no OTP source is copied.

This file keeps open work only:

- Completed steps (tier OPT0, most of OPT1 including OPT1.11 and OPT1.13, OPT3, OPTM.1-6): see
  [20-finished.md](20-finished.md).
- Rejected steps (OPTM.1 and OPT1.10 remainders): see [00-reject.md](00-reject.md).

**NAMING CONVENTIONS** The optimization steps use prefixes based on their area of concern:

- OPT<id1>.<id2> - optimization tasks
  - OPT4.<id2> - slow paths outside 69A found by the long-test review (2026-11-22)
- OPTM.<id2> - manual optimization tasks added by the human

## Working rules for plan 20 steps

- Commit each step as soon as it is done (gate green); don't batch steps (user direction
  2026-10-12).
- Prefix the commit subject with `[plan20]`, then the step code and title, e.g.
  `[plan20] OPT0.1. Inline frame transfers`.
- The plan 11 gate applies:
  - `check-quality` first (clang-tidy and Lizard, no suppressions)
  - then fast CTest and clang-format
  - docs updated: `docs/`, `.agents/arch.md`, `.agents/files.md`, `docs/differences.md` for
    observable differences
- When a step is done, remove it from this file and add a 1-2 line bullet with its commit hash and
  headline speedup to `20-finished.md`.

## Sources

- PR: <https://github.com/garazdawi/otp/pull/855>, "Implement T2 JIT" (open, branch
  `lukas/erts/beamjit2`, 293 commits, head `d80e30e29d`, 2026-07-18).
  - Planning commit named by the user: `a7fafb9567` (2026-07-05); the head holds the complete plan,
    so this file is based on it.
  - `PLAN/T2FULL/00`–`22` plus `census/*`, `PLAN/T2/*`, `PLAN/verification/*`
  - `erts/emulator/internal_doc/BeamAsmTier2.md`, the final architecture guide
- The PR text also cites `24_deepening_campaign.md` and `25_tmc_technique_a.md`, which are not
  reachable on any fetched ref. The TMC design is `lib/compiler/internal_doc/tail_modulo_cons.md` on
  branch `lukas/erts/tmc`.
- Local refs, fetched only and never checked out (the `maint-29` pin is unchanged); read with
  `git -C references/otp show <ref>:<path>`:
  - `refs/remotes/garazdawi/pr855`
  - `refs/remotes/garazdawi/tmc`

## How to read T2 evidence for Clause

1. **Every T2 speedup is measured against BeamAsm T1**, which already has:
   - inline guard BIFs and small-int arithmetic, inline bump allocation
   - native direct calls (~20 cycles), register-cached X registers
   - shared-keys flatmaps, appendable binaries and a literal pool

   Most of these are now done in Clause (tier OPT0). Step 69A measured Clause O2 at 20.2x slower
   than OTP JIT at the start of plan 20 (worst kernels: `map_put` 618x, `binary_match` 492x,
   `binary_append` 462x).

2. **Null results depend on the baseline.** T2 found inlining for call overhead alone gives 0 +/- 1
   % because a T1 call is cheap; Clause's calls were costly until OPT0.1 made transfers inline.
3. **T2's deopt, profiling and tier-up machinery does not apply** (no T1 to fall back to). The
   usable content:
   - the transforms
   - the IR shapes that make them legal (cursor IVs, raw values outside GC slots)
   - the measurements and the correctness invariants
   - a runtime-profile item can be replaced by a static inference fact or optionally LLVM PGO
4. **Clause can do what OTP cannot:** OTP never inlines across modules (hot code loading); Clause
   builds whole executables, so cross-module inlining of `lists`, `maps` and user helpers is open
   unless a module is marked upgradable.
5. **Methodology from the T2 record** (`08_v1_loop_tier.md` §2.3, `16_retrospective.md` §3–4):
   - Size a pool with cycle samples (perf/ETW), not call counts.
   - Eligible does not mean a win: each optimization must prove it removes work, with a negative
     control.
   - Run a cheap static census of applicability before building machinery.
   - Run a differential harness against OTP golden output (results, error terms, output ordering).

## Measured T2 results (reference numbers)

| Mechanism                                                       | Result vs T1                                                                      | Source                                             |
| --------------------------------------------------------------- | --------------------------------------------------------------------------------- | -------------------------------------------------- |
| Loop recovery + fused-guard leaf inlining (`total/2`)           | 1.97× min, 1.85× median                                                           | `mvp/OUTCOME.md`                                   |
| Binary scan: match-context in registers + loop ownership + SWAR | 5.56× isolated (2.0 → 11.8 GB/s); 6–10 % end to end on `json:decode`              | `GBIN_OUTCOME.md`                                  |
| Byte scan-and-count kernels (shipped)                           | 2.5–3.1× on Apple Silicon; up to 16× digit scan on server ARM                     | `15_scope…`, `BeamAsmTier2.md`                     |
| Integer/float tail loops with register-homed accumulators       | 1.3–3.8× (single accumulator ~2.4×)                                               | PR text                                            |
| Register-pressured high-arity loops (register homing)           | from 1.6× slower to 1.6–1.8× faster                                               | PR text                                            |
| Flatmap shape guard + direct offset load                        | 1.64× (2 fields); codegen ceiling 2.0–13.6×                                       | `G31_GMAP_OUTCOME.md`, `map_monomorphic_design.md` |
| `maps:find` `{ok,V}` fused into the consumer branch             | ≈7× isolated, but no real call sites found                                        | `BeamAsmTier2.md`                                  |
| Inlining for call overhead only                                 | null, 0 ± 1 %                                                                     | `G3_OUTCOME.md`                                    |
| Cold-arm pruning / branchy dispatch                             | null, 1.01–1.02×                                                                  | `G31_GMAP_OUTCOME.md`                              |
| Body-recursion → loop (Y-homed)                                 | parity; ≈1.37× only on 10-element lists                                           | `BeamAsmTier2.md`                                  |
| TMC (compiler level)                                            | O(1) stack; front-end 2 uses 2–4× less heap; often ~2× faster in the 10k–1M range | `tail_modulo_cons.md`                              |

On OTP about ⅓ of real time is JIT'd Erlang; the rest is C BIFs and GC (`erts_maps_put`, `eq`,
`erts_cmp_compound`, `do_minor`). Clause's runtime services are the equivalent pool, so making them
fast is itself a target.

## Measured priorities (pinned 69A run 2026-10-21, HEAD 71ec52f8)

- Pick work by benchmark impact (user direction 2026-10-16).
- The goal is to be faster than OTP on every kernel (user direction 2026-10-20): a kernel already
  ahead still owns a step, ranked by its ratio below the kernels behind.
- The run (`benchmarks/history/reports/pekarnya/2026-10-21-71ec52f8.txt`):
  - every program pinned to the P-cores (`--cpus performance` = logical 0-15)
  - each kernel in its own process, kernels sized to 1 s or more
  - Clause O2 1.28x ahead of OTP JIT by geomean (20.2x slower at the start of plan 20)

Every kernel by Clause / OTP time, worst first, with the open step that owns it ("—": no open step;
later numbers in parentheses):

| Kernel                   | Clause / OTP (ms) | Ratio | Owner                                                           |
| ------------------------ | ----------------- | ----- | --------------------------------------------------------------- |
| file.small_files         | 1256 / 1187       | 1.06x | file kernels (OS-bound; 0.81x pinned later)                     |
| dataproc.small_map       | 1544 / 1501       | 1.03x | OPT1.6 remainder (~0.84x alone after the caches)                |
| file.read_line           | 1514 / 1545       | 0.98x | OPT3.23 (0.92x later)                                           |
| file.read_file           | 1471 / 1514       | 0.97x | file kernels (page faults)                                      |
| file.large_write         | 1000 / 1029       | 0.97x | — (0.88x later)                                                 |
| datagen.map_put          | 1589 / 1664       | 0.96x | OPT3.15 remainder                                               |
| msg.ring                 | 1355 / 1472       | 0.92x | OPT3.23 (~0.80x later)                                          |
| gc.long_lived_churn      | 1195 / 1326       | 0.90x | OPT3.20 (collector, unprofiled)                                 |
| datagen.list_to_tuple    | 1408 / 1605       | 0.88x | OPT3.21 (unprofiled)                                            |
| dataproc.binary_match    | 1100 / 1277       | 0.86x | loop bookkeeping (a 32-bit stride sum; byte scans do not apply) |
| file.large_read          | 1203 / 1455       | 0.83x | — (0.74x later)                                                 |
| gc.grow_shrink           | 860 / 1068        | 0.81x | OPT3.20                                                         |
| socket.udp_round_trip    | 1212 / 1511       | 0.80x | OPT3.22 (sockets, unprofiled)                                   |
| socket.tcp_echo          | 1294 / 1636       | 0.79x | OPT3.22                                                         |
| datagen.binary_append    | 840 / 1098        | 0.76x | OPT3.6 remainder                                                |
| socket.tcp_connect       | 1151 / 1510       | 0.76x | OPT3.22                                                         |
| dataproc.map_foldl       | 1122 / 1465       | 0.77x | — (0.42x after OPT1.12 part 1)                                  |
| msg.ping_pong            | 1110 / 1495       | 0.74x | OPT3.23                                                         |
| msg.large_message        | 813 / 1099        | 0.74x | — (one copy per send, unprofiled)                               |
| dataproc.term_to_binary  | 1053 / 1496       | 0.70x | term_to_binary remainder                                        |
| datagen.list_of_tuples   | 1063 / 1517       | 0.70x | — (swings ~15% on code layout alone)                            |
| gc.short_processes       | 1113 / 1665       | 0.67x | OPT3.5 remainder                                                |
| dataproc.comprehension   | 896 / 1424        | 0.63x | OPT1.3 remainder (0.44x after OPT1.12 part 1)                   |
| datagen.string_build     | 591 / 1047        | 0.56x | —                                                               |
| dataproc.map_update      | 649 / 1235        | 0.53x | —                                                               |
| dataproc.int_to_list     | 422 / 908         | 0.47x | —                                                               |
| dataproc.sort            | 501 / 1113        | 0.45x | —                                                               |
| msg.fan_in               | 576 / 1388        | 0.42x | OPT3.23                                                         |
| gc.explicit_collect      | 594 / 1615        | 0.37x | OPT3.20                                                         |
| datagen.bigint_factorial | 210 / 1145        | 0.18x | —                                                               |

Repeatability:

- The bce423f3 run the same day matched within 5% on 20 of 30 kernels for both systems.
- Noisy: bigint_factorial (OTP spreads 37%), file.small_files (Clause 39%), term_to_binary (OTP
  19%), short_processes (OTP 36%), map_put (1.02x in the other run), list_of_tuples (layout).
- Confirm a ratio near 1.0x with interleaved pinned runs of the kernel alone before building.

## Profiling on Windows

- **Runtime with symbols:** a runtime-only build dir, e.g. `build/prof`
  (`-DCLAUSE_BUILD_COMPILER=OFF`, `CMAKE_CXX_FLAGS_RELEASE=/O2 /Ob2 /DNDEBUG /Z7`).
  - Link the kernel with the Release
    `clau -O2 -g --runtime-library build/prof/lib/Release/clause_runtime.lib`.
  - Time the same kernel on OTP (`erlc`, `erl -noshell -eval`) for the target.
- **Sampler (no admin):** kernel ETW (`xperf -on`, `wpr -start`) is refused without elevation even
  with "Profile system performance" and Performance Log Users (the kernel logger is admin-only; UAC
  filters the token). The VS Standard Collector runs as a service and works:
  - `VSDiagnostics.exe start N /launch:<exe> /launchArgs:<args>
/loadConfig:<Collector>\AgentConfigs\CpuUsageHigh.json`, then
    `VSDiagnostics.exe stop N /output:<file>.diagsession` (under
    `<VS>\Team Tools\DiagnosticsHub\Collector`).
  - The `.diagsession` is a zip holding `*/sc.user_aux.etl`; with `_NT_SYMBOL_PATH` at the exe's
    folder, `xperf -i sc.user_aux.etl -o out.txt -symbols -a profile -detail` lists weight per
    function; filter by the exe.
- **Fallback:** a cdb sampler (`cdb -pv -p PID`, `~* kc 50` per attach) gives stacks but only ~1
  sample per 1.4 s; run it 90-150 s.
- **Matching CRT:** the profiling build must use the main build's CRT
  (`-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DCLAUSE_MSVC_ITERATOR_DEBUG_LEVEL=0`); with /MD the
  map kernels ran 2x slower.

## Timing on P-cores and E-cores

- The dev host is a hybrid i9-14900KF: 8 P-cores with hyperthreading (logical CPUs 0-15) and 16
  E-cores (logical 16-31). Windows may place an unpinned kernel on an E-core, and that alone swings
  its time up to 2x between runs.
- Time every before/after and OTP comparison pinned to P-cores, Clause and OTP alike:
  - `cmd /c start "" /b /wait /affinity 5554 kernel.exe`, and the same prefix for
    `erl.exe -noshell -eval ...`
  - mask `0x5554` is logical 2, 4, ..., 14: one hyperthread on each of P-cores 1-7, leaving core 0
    and the sibling threads free
- `benchmarks/run.py` pins every program to the P-cores by default (`--cpus performance`, logical
  0-15) through its job object; 69A runs before 2026-10-21 were unpinned and mix core placements.
- Programs take `--scheduler-cpus` to bind their own workers.
- Keep other heavy jobs (builds, CTest, tidy) off the machine while timing.
- Run file kernels in a directory under `F:\CLAUSE` (as `benchmarks/run.py` does,
  `build/bench/runs`): in the user's Temp folder file creation is ~5x slower for Clause programs
  (small_files 6.1 s against 1.2 s; OTP's `erl.exe` is not slowed there, likely real-time scanning
  of the unsigned program).

## Tier OPT3: runtime gaps of the 69A kernels

Steps by their kernels' ratio to OTP JIT in the pinned 2026-10-21 69A run (see
[Measured priorities](#measured-priorities-pinned-69a-run-2026-10-21-head-71ec52f8)), largest first;
steps whose kernels are already ahead stay, ranked lower. Profile each kernel before building (see
[Profiling on Windows](#profiling-on-windows)).

### OPT3.23 remainder: message signals

Kernels (pinned 0-15, against OTP, 2026-10-30 after part 3): ring 0.71x, ping_pong 0.51x, fan_in
0.20x. Setup alone (`ring(1000, 1)`) is still 1.8x OTP: 3.5 us a process against 1.9.

- **Concurrent pairs scale badly: 3.1x behind OTP.** 16 ping-pong pairs at once (`pairs(16, 5000)`
  in the A/B program of part 3) take 2481 ms against OTP's 802, while one pair is 0.51x of OTP:
  every hop still takes the executor mutex twice (the send to a parked receiver and the slice end),
  so 16 workers contend on one lock. This is now the largest message gap and needs the per-process
  signal locks below; add `pairs` to 69A when it is built.

- **Part 1 re-measured at f4e5f3e0:** HEAD against HEAD with 1b14da68 reverted (runtime-only
  Release builds, one clau, 2 x 7 interleaved pinned rounds).
  - ring_setup 0.84x, short_processes 0.88-0.91x: the setup gain holds.
  - ring 1.02-1.04x and ping_pong 1.02-1.05x slower (ring's first run did not overlap); fan_in
    within noise (15-31% spread).
  - Suspect: the embedded stack words and mailbox nodes enlarge each context across 1000 live
    processes; unconfirmed, and layout alone can move a few percent.

- **Ring is process lifecycle, not hops:** `ring(1000, 500)` runs 315 ns a hop against OTP 407;
  `ring(1000, 1)` setup is 1.8x OTP's per process.
- **Context and first heap block refaults** (ring and short_processes): the NT heap decommits and
  refaults the context (3.8 KB) and first heap block (1.9 KB), ~25% of setup samples, as the spawner
  allocates them and other workers free them.
  - A shared recycler of those blocks needs a multi-worker negative control (a global lock on every
    small heap block).
- **Executor mutex on wakes:** since part 2 only a send that wakes a parked receiver takes the
  executor mutex; ping_pong and ring wake on every hop.
  - Part 3 dropped the run queues' lock from such a hop; SRW acquire/release is still ~9% of a
    single ping_pong (the executor mutex at the send and at the slice end).
  - Candidate: per-process signal locks as ERTS, so a wake locks only its receiver and a slice end
    that parks locks only itself.
- **Call round trips:** the file.read_line profile (a call per line) shows monitor plus demonitor of
  the call ~14% (a map node and a reference each).
- Measured null or worse: batch stealing (half the victim's queue); sends that buffered every
  message (OPT3.5B, allocator contention on fan_in; part 2 still copies straight into a parked
  receiver, so only messages to receivers that are not parked are buffered).

### OPT3.15 remainder: owned map loop parameters (map_put 0.96x)

- `maps:put/3` in a self tail loop (`map_put(N, M) -> map_put(N - 1, maps:put(N, V, M))`) copies
  the path per insert, since the map arrives as a parameter.
- A map-loop variant owning that parameter from the second step on (as binary loops own their rest,
  OPT1.4C), with `maps:put/3` lowered to an update, would insert in place.

### OPT3.20 collector (long_lived_churn 0.90x, grow_shrink 0.81x, explicit_collect 0.37x)

- Unprofiled since OPT3.5D (generational collection and per-kind scans).
- Programs whose phases share one process still pay for heaps an earlier phase grew or for a large
  shrunk block (69A no longer shows it: each kernel runs in its own process since a4659943).
- ERTS's own sizing measured worse in Clause (see `docs/runtime-heap.md#generations`).
- **Full collections of a large live heap** (VAL16 review, 2026-11-22, Debug runtime, loaded
  machine): each `erlang:garbage_collect()` with about 1.6M live words of lists took 50-60 ms, and
  `forward_lists` with about 290 of them ran 15-18 s against OTP's 1.1 s. 69A's explicit_collect
  is ahead on Release, so re-measure this shape there first: long cons chains may behave unlike the
  kernel's heap.

### File kernels (read_file 0.98x, small_files 0.81x)

- read_file is kernel copying plus faults on the fresh pages of its 16 MB reply (~25%); a cache of
  large freed binary buffers would spare them.
- small_files is file creation and deletion in the OS (~115 and ~50 us a file, both systems; runs
  swing bimodally).

### OPT3.21 list_to_tuple (0.88x, unprofiled)

- `list_to_tuple(lists:seq(1, 1000))`; both are builtins.

### term_to_binary remainder (0.70x)

- Before OPT3.18, kernel page faults were ~13% of samples (the off-heap result binary and the
  decoded term's heap fragments each call).
- The codec itself is ~65%: decode loop, `Writer::integer`, `Reader::next_integer` not inlined.
- A single-append `tag + value` write measured slower on MSVC.

### OPT3.22 sockets (udp_round_trip 0.80x, tcp_echo 0.79x, tcp_connect 0.76x, unprofiled)

- Port operations on the Asio thread.

### OPT3.6 remainder: binary append (0.76x)

- Per 4-byte append the inline path allocates a 4-word sub-binary (as OTP does).
- Collection of those cells is ~13% of the kernel, the growth service ~24% (bits_service,
  `ProcessHeap::reserve` making a fragment when the young heap is full).

### OPT3.5 remainder: short processes (0.67x)

- Picks and slice ends under a per-process lock (full ERTS model).
- Each child's own collections were ~53% of CPU at 32 workers.

## Steps outside the 69A metric

Real Erlang programs lean on these, though no 69A kernel shows them (review of parked OPT0
follow-ups, 2026-10-17). Run in this order, one commit each.

- **OPT3.13 remainder:**
  - more portion builtins can become quick builtins (`lists:reverse/2`, `'--'/2`)
  - more binary-module builtins direct
  - list_to_atom stays at 70 ns against OTP 9 in `AtomStorage::intern` (a shared lock and a
    `std::map` of spellings)
- **OPT3.14 remainder:**
  - atom `<` still pays the comparison service call (27 ns against OTP 10); an order rank per atom
    readable from generated code would make it a word compare
  - compound terms holding atoms (tuple keys) still take `structural_order` with `Term`s

## Tier OPT4: slow paths found by the long-test review

Added 2026-11-23 (user direction) from the VAL16 review of the long tests
([11-finished.md](11-finished.md)). No 69A kernel shows these paths.

- **The numbers are weak evidence.** They were measured on the unoptimized Debug runtime
  (`build/debug`) on a loaded machine, unpinned; the OTP times are of the same program under OTP 29.
  The Release ratios may be much smaller: `gc.explicit_collect` is 0.37x of OTP in 69A while the
  Debug review saw full collections 15x behind.
- **First action of every step:** write the kernel into `benchmarks/` (`bench_library.erl` or a new
  group), time it on the Release runtime against OTP, pinned (see
  [Timing on P-cores and E-cores](#timing-on-p-cores-and-e-cores)). A step whose kernel is already
  ahead of OTP closes with that number in `20-finished.md` and no code change.
- **The golden cases no longer show the sizes below.** VAL16 cut them to threshold sizes; the
  kernels use the sizes given here.
- Suspects are marked as such: none was profiled. Profile before building.
- Steps are ordered by measured ratio, largest first; the two compile-time steps come last.

**Tools of the tier** (host-local, `.state/scripts/`): `bench_configure.cmd` (the Release tree
`build/bench`), `prof_build.cmd` (`build/prof`, the runtime with `/Z7` symbols), `profile.py EXE
[args]` (VS collector, then the hottest functions; ntdll resolves through the symbol cache
`F:/CLAUSE/scratch/symcache`), `step_gate.cmd quality|fast`, `ctest_label.cmd <label>`. Profiled
programs are linked with `build/bench`'s `clau -O2 -g --runtime-library build/prof/lib/Release/
clause_runtime.lib`; the ones used are in `F:/CLAUSE/scratch/opt4/prof` and `.../interp`.

**Release timings** (2026-11-23, `benchmarks/bench_paths.erl`, `make-benchmark.bat --only
bench_paths --no-lto`, pinned 0-15, idle PC). "Before" is HEAD `8fb2774a` (median of 3), "after" is
HEAD `b95c8c0f` (median of 5) with OTP timed in the same run. The Debug ratios of the steps
overstate most gaps:

| Kernel (`paths.`)       | OTP JIT ms | Clause before | Clause after | After / OTP |
| ----------------------- | ---------- | ------------- | ------------ | ----------- |
| `dictionary_tuple_keys` | 1.4        | 3166          | 1.6          | 1.10x       |
| `unicode_nfc` (nfd, nfkc, nfkd alike) | 7.4 | 115      | 60.5         | 8.2-8.6x    |
| `unicode_category`      | 3.4        | 47.4          | 18.9         | 5.59x       |
| `raise_catch`           | 50.3       | 568           | 32.9         | 0.66x       |
| `ets_insert_ordered`    | 56.9       | 268           | 186          | 3.27x       |
| `ets_tab2list`          | 28.1       | 126           | 95.6         | 3.41x       |
| `unicode_property`      | 4.7        | 20.0          | 19.2         | 4.07x       |
| `map_put_get_30`        | 14.8       | 54.6          | 9.5          | 0.64x       |
| `list_merge`            | 16.8       | 58.3          | 9.2          | 0.55x       |
| `map_update_with_8`     | 5.6        | 12.1          | 11.7         | 2.07x       |
| `ets_interleaved`       | 363        | 739           | 640          | 1.76x       |
| `ets_insert_set`        | 96.2       | 165           | 151          | 1.57x       |
| `list_length`           | 262        | 300           | 265          | 1.01x       |
| `map_update_with_30`    | 15.4       | 13.5          | 13.6         | 0.88x       |
| `list_split`            | 27.1       | 10.6          | 9.9          | 0.36x       |
| `dictionary_atom_keys` (control) | 51.6 | 155         | 160          | 3.09x       |

The control shows a gap of its own, not caused by the tier: `put`/`get` over four atom keys is 3.1x
behind OTP (the builtin call and the linear scan under the index threshold; not profiled).

### OPT4.1 ETS: interleaved portions, inserts and `tab2list`

- **Measured:** `ets_portions`' `interleaved()` took 1.9-3.3 s a round against OTP's 10 ms (190x or
  more). On 100000 objects: `insert` 200 ms, `tab2list` 245 ms, `ordered_set` insert 490 ms (no OTP
  time taken).
- **Where:** `runtime/src/ets/` (`table`, `hash_index`, `tree_index`), `builtins/ets/`,
  `library/stdlib/ets.erl`.
- **Open:** which part of `interleaved()` is slow (portions resumed from a continuation while other
  calls edit the table); time the three bulk operations against OTP.
- **Keep:** traversal order and continuation results as the `ets_portions` and `ets_concurrency`
  goldens fix them; fixation semantics.
- **Release baseline** (100000 objects): `ordered_set` insert 268 ms against OTP's 58.8 (4.6x),
  `tab2list` 126 against 30.3 (4.2x), `set` insert 165 against 106 (1.55x), `interleaved()` 739
  against 408 (1.8x; OTP is slow here too, the Debug 190x was the unoptimized runtime).
- **Profiles** (2026-11-23, `build/prof`): `ordered_set` insert 52% in `key_of` through the checked
  `Term` API (`Term::kind`, `TermAccess::object`, `is_tuple`) at every tree comparison; `tab2list`
  the graph copier per object (`trusted_cell` 22%, reservations); `set` insert the detached copy
  of each object (heap allocation and release about 30%) and bucket growth.
- **Done** (`6ec84eb5`): `key_of` reads the key from the tuple cell; `copy_out` returns immediates
  as they are and rebuilds tuples of immediates from their words (every ETS read, not only
  `tab2list`). Profiles after: ordered insert is the `std::set` itself (`TreeIndex::insert` 21%,
  `key_of` 9%), `tab2list` reads the stored objects (`copy_out` 24%).
- **Timed** (idle PC, 100000 objects): `ordered_set` insert 268 to 186 ms (OTP 56.9, 3.3x),
  `tab2list` 126 to 95.6 (OTP 28.1, 3.4x), `interleaved()` 739 to 640 (OTP 363, 1.8x), `set`
  insert 165 to 151 (OTP 96.2, 1.6x).
- **Second change** (ETS walks, 2026-11-23). Profile of `tab2list` at `23b141d8`: `copy_out`
  22%, then 20% in the C heap (a `std::vector` of each slot's objects in `Table::visit_slot`) and
  the generic reservation for each result cons and, once the heap block was full, for each tuple.
  - `visit_slot` reads a slot into an inline buffer (`SlotObjects`);
  - the walk's result cells are bumped (`cons_of`);
  - `TermAccess::bump` takes the newest fragment when the heap block is full, as
    `HeapStorage::area_for` does, so a builtin that outgrows the block keeps bumping until its
    next safepoint (every bumped builder gains).
- **Timed** (idle PC, median of 5): `tab2list` 95.7 to 38.4 ms (OTP 27.4, 1.4x), `interleaved()`
  655 to 557 (OTP 354, 1.57x); `ordered_set` insert 189 (OTP 57.8, 3.3x) and `set` insert 150
  (OTP 95.3, 1.57x) unchanged.
- **Third change** (ETS inserts, 2026-11-23). Profiles at `23b141d8`: `ordered_set` was
  `TreeIndex::insert` 25% + `key_of` 9% + `key_order` 8% and the C heap 13%; `set` the C heap 21%,
  `DetachedTerm` 18%, `HashIndex::insert` and `resize` 14%.
  - a tuple of immediates is detached word for word (`DetachedTerm::flat_copy`), without the graph
    copy;
  - a tree node keeps its key word beside the object, so a comparison on the way down reads the
    node alone;
  - a key after the tree's last one is inserted at the end without a search (keys arriving in
    order: the `ets_insert_ordered` kernel is such a load, `ets_insert_shuffled` is not);
  - `stored_objects` reserves the whole batch.
- **Timed** (idle PC, median of 5): `ordered_set` insert in order 189 to 88.4 ms (OTP 57.4, 1.54x),
  shuffled keys 152 (OTP 77.6, 1.96x; about 190 before by the in-order figure, not timed),
  `set` insert 150 to 131 (OTP 98.8, 1.33x), `interleaved()` 557 to 506 (OTP 355, 1.43x),
  `tab2list` 40-42 (1.5x).
- **Open:** what is left is the object store. `ordered_set`: a `std::set` node per object beside
  its detached block (two C heap blocks and two cache misses per level); `set`: one C heap block
  per object and its release (`ets:delete/1` is inside the kernels), bucket growth. Both need
  pooled blocks or objects inside the index nodes (a B-tree for the tree), not a local fix.

### OPT4.2 remainder: `maps:update_with` on a small map

- The map part is done (`b3bb6d9d`, see `20-finished.md`): the 30-key kernels are ahead of OTP.
- **Left:** `maps:update_with/3` with 8 keys, 78000 updates: 11.7 ms against OTP's 5.6 (2.07x),
  unchanged by the step. The profile is the generated `update_with` loop and the fun call (32% +
  apply), not the map.
- **Where:** `library/stdlib/maps.erl` (`update_with/3,4`), the fun apply path.

### OPT4.3 remainder: `mnesia_remote_dirty` with an OTP node

- **Measured** (Debug, 2026-11-22, not looked at since): `mnesia_remote_dirty` with OTP as node a and
  Clause as node b took 2.1 s against 0.8 s.
- **Step:** time its phases as OPT4.3 did (`F:/CLAUSE/scratch/opt4/mnesia/run.py`: a copy of the
  case whose `show/2` prints the milliseconds since the last one); a whole-second figure there would
  be another wait, not work.
- **Gate:** the `mnesia` label's golden cases (`.state/scripts/ctest_label.cmd mnesia`).

### OPT4.6 Unicode normalization and property lookups

- **Measured** (78000 calls each): `unicode:characters_to_nf*_list/1` 210-230 ms a form against
  4-34 ms on OTP; category and property lookups 63-88 ms against 2-3 ms (25x or more).
- **Where:** `library/stdlib/unicode.erl`, `unicode_util.erl`, `clause_unicode.erl`,
  `runtime/src/builtins/unicode/`.
- **Release baseline:** normal forms 109-116 ms against OTP's 7.8-8.4 (14x), `category` 47.4
  against 3.5 (13.6x), properties 20.0 against 4.9 (4.1x).
- **Profiles** (2026-11-23, `build/prof`): neither the tables nor Erlang loops (the functions are
  C++ builtins). `category/1`: 26% `AtomStorage::intern_spelling` + 16% `memcmp` + 12% ntdll
  (locks), interning the two category atoms by spelling on each call. Normal forms: 32% ntdll, the
  heap allocations of about ten small vectors per cluster.
- **Done** (`ce7e1f86`): category tuples from cached literal atoms (`CATEGORY_ATOMS`), clusters,
  decompositions and term lists in inline small buffers, an insertion sort for canonical order.
  Profiles after: no ntdll and no interning; what is left is the `Term` API (`Term::kind` 11%, heap
  reservations).
- **Timed** (idle PC, 78000 calls): normal forms 109-116 to 60-64 ms (OTP 7.1-7.8, 8.2-8.6x),
  `category` 47.4 to 18.9 (OTP 3.4, 5.6x), properties 20.0 to 19.2 (OTP 4.7, 4.1x, not touched).
- **Second change** (word-level forms, 2026-11-23):
  - `category/1`, `is_whitespace/1`, `is_id_start/1` and `is_id_continue/1` are raw bodies (the
    code point from its word, a fixed atom word back; categories tested as bits, not names);
  - the tables are searched through a block index (`table_index.cpp`: the entries of each 256 code
    points), not by a binary search of the whole table;
  - `characters_to_nf*`: a list of code points each a cluster of its own (`lone_cluster`, gc/1's
    plain case) is normalized from its cell words into the text with no term per cluster, the
    cluster walk takes over at the first other cell; an ASCII list (Latin-1 for nfc) is returned
    as it is; the result list is built from words.
  - Found by the new fixture texts and fixed: a surrogate code point made the `_binary` forms
    encode it, where OTP raises badarg.
- **Timed** (idle PC, median of 5): normal forms 60-64 to 28-34 ms (OTP 7.0-7.8, 3.8-4.3x),
  `category` 18.9 to 12.6 (OTP 3.4, 3.7x), properties 19.2 to 8.1 (OTP 4.7, 1.7x).
- **Third change** (bumped word builders, 2026-11-23): the profile after the second change had
  the result's allocation through the generic reservation (`ProcessHeap::reserve`,
  `HeapReservation`, `HeapStorage::mark`/`take`, `publish`) at about 35% of `category/1`.
  `TermFactory::tuple_of_words` and `list_of_words` now bump their words off the heap block when
  they fit (`TermAccess::bump_tuple`, `bump_list`, as generated code allocates; the reservation
  stays the fallback), and `tuple_of`/`list_of` (`builtins/portions.hpp`) do it with no factory.
  Every word-level builder gains (ETS `copy_out`, maps, merges).
- **Timed** (idle PC, median of 5): normal forms 28-34 to 20-24 ms (OTP 7.1-7.9, 2.7-3.0x),
  `category` 12.6 to 7.4 (OTP 3.4, 2.2x), properties 8.1 (1.7x); ETS `tab2list` 95.7 to 80.8.
- **Fourth change** (direct calls, 2026-11-23): `unicode:category/1`, `is_whitespace/1`,
  `is_id_start/1`, `is_id_continue/1` and the eight `characters_to_nf*` are direct builtins (they
  never trap or wait), so generated code calls them without a frame transfer.
- **Timed** (idle PC, median of 5): properties 8.1 to 4.4 ms (OTP 4.7, 0.93x), `category` 7.4 to
  5.6 (OTP 3.4, 1.66x); normal forms 19.6-23.5 (OTP 7.3-7.9, 2.7-3.0x; the kernel calls them
  through a fun, which takes the frame entry).
- **Open:** normal forms: the call of a builtin through a fun (`CLAUSE_apply_v1`, frame entry, the
  typed adapter's `Term`s) and the decomposition itself; `category/1`: the two atom lookups
  (`AtomStorage::intern` checks the cached word against the atom table; the 30 tuples could be
  constants).

### OPT4.7 Interpreted calls (`clause_interp`)

- **Measured:** 65-80 us per interpreted call (`interpreted_modules`' `deep(30000)` 2.5 s alone).
  OTP runs the same module as loaded BEAM code, so there is no like-for-like OTP time; take OTP's
  `erl_eval` on the same forms as the reference.
- **Where:** `library/stdlib/clause_interp.erl`, `runtime/src/builtins/interpreted.cpp`.
- **Open:** the cost per call split between the `error_handler` route into the module, the frames
  kept in the process dictionary (`'$clause_interp_stack'`) and the evaluation itself.
- **Profile before** (`build/prof`): flat, but 14% C++ exception unwinding in ntdll:
  `clause_erl_eval`'s matcher throws `NoMatch` for every clause that does not match (`count(0,
  Acc)` on each call); the bindings orddict orders variable names through `structural_order`
  (about 8%).
- **Done** (`a51cfbd9`):
  - `Glancer` looks at a pattern's simple nodes (literals, `[]`, conses, tuples, new variables) in
    the matcher's order and answers `nomatch` without a throw; anything else goes to the matcher;
  - `structural_order` orders two atoms by `atom_order` before its walk (every caller: orddicts,
    `lists`, ETS keys).
- **Timed** (idle PC, Release, `interp_a:deep(300000)`): 2.42 to 1.78 s, 5.9 us an interpreted
  call. OTP's `erl_eval` on the same forms with a local function handler
  (`F:/CLAUSE/scratch/opt4/interp/otp_eval.escript`): 0.23 s, 0.77 us a call. Clause is 7.7x
  behind.
- **Profile at `085481eb`** (1.80 s): still flat. `Term::kind` 11%, the evaluator's own loop
  (`seq.cycle`) 8%, the C heap 7.5% (vectors in the builtins `erl_eval` calls), reservations 6%,
  then the bindings orddict (`collections::find`, `compare`, `merge_bindings`), atom lookups and
  `persistent_term:get/2` of the module image at every non-local call.
- **Open:** not like for like: every operator and call of interpreted code goes through
  `clause_interp:nonlocal/4` (line tracking in the process dictionary, the shadow stack, tail
  calls, a `persistent_term` lookup to tell interpreted modules from compiled ones), which OTP's
  bare `erl_eval` with a local handler does not do. A real gain needs the evaluator restructured
  (operators of `erlang` applied without the handler, bindings and module images kept in the
  evaluator's state), not another local fix.

## Invariants of finished tier OPT0 steps

- **OPT0.2:** a split fast/slow lowering (`length/1`, bignum comparison) is atomic; no pass may
  delete the slow tail.
- **OPT0.4:** the in-place map proof (`semantic/map_ownership`) treats every map expression as
  freshly built:
  - constant maps moved into the literal pool must be excluded
  - maps and binaries stay with their services

## Tier OPT1: static compiler optimizations (directly applicable, no profile)

Ordered by measured T2 value and how well each fits an AOT compiler. The 69A kernels these target
are already ahead of OTP (small_map ~0.84x alone, map_foldl 0.77x, binary_match 0.86x,
comprehension 0.63x), so they rank lower but stay (the goal is beating OTP everywhere); they also
pay off in real programs (euler, luerl, json).

### OPT1.14 remainder: header reset in self loops

Every self tail call loads, tests, decrements and stores `FrameState::reductions` and tests `slow`;
with the frame-header memset, the `live` store and the stack/frame reloads that is ~8 memory
operations per step around a 5-instruction body. Reductions are not observable (`process_info`
reports 0), so only scheduling fairness constrains this. Open:

- **Header reset:** a body with no continuations and no handlers never sets the resume or handler
  word, so its self call can skip the memset.
  - An experiment dropping it in a body with a call looped forever: the resume word must stay reset
    there.
  - Likewise the `live` store when no service sets it.
- **Merged cycles** (OPT1.1C) still spend reductions through the field; a tail call to a peer of a
  merged cycle could skip its reduction as self calls do.
- Notes from the finished parts:
  - The self call still tests `slow` (profiling and tracing must see each step).
  - Branching to the body start instead of the prologue kept every frame address live across the
    loop and spilled (mul_loop +11%).
  - Without likely-branch weights the budget register pushed reloads into the hot path
    (binary_match +8%).
  - mul_loop stays ~8% slower pinned with a clean, spill-free hot path (layout).
- Gate:
  - count_up, sum_list, mul_loop kernels vs OTP; 69A
  - a spinning leaf loop must still let other processes run (msg ring with a busy process)
  - `--max-reductions`-style fairness tests if any

### OPT1.3 remainder: range-proven overflow elimination and wider guard fusion

LLVM speculates the checked add above the tag test (costs ~1% on float-only luerl euler). Open:

- **Overflow-guard elimination:** drop the per-iteration overflow guard when a range proves no
  overflow, e.g. a loop counter bounded by list length or `bit_size`. Also drop redundant tag
  guards.
- **Guard fusion:** test the tags of more than two operands in one mask. Use **AND, not OR**: the
  MVP's `(A|F)&0xF==0xF` bug accepted mixed types.
- **Integer-typed operands:** `integer()` operands still carry the float fallback (code size, spills
  in loops such as `mul_loop`).
- **Proofs:** `codegen/proofs` drops checks for proven smalls. Extend this to:
  - comparisons and `band`/`bsl`
  - integer range facts from F34 inference, the equivalent of `ssa_opt_ranges`

### OPT1.5 remainder: more byte-scan shapes

Census 2026-10-29: about 15 byte-class scan loops in stdlib, luerl and emqx; OTP's own `json`
already scans 7 bytes at a time in source (`<<W:56, ...>>` with a SWAR guard). Open:

- **Worst case:** the scan clause alternates with another clause every byte: +18% from the probe; an
  adaptive probe could skip it after short runs.
- **Long runs:** several 16-byte steps per Erlang step (spending reductions per step).
- **More shapes:**
  - literal-byte scan clauses (`f(<<$a, R/binary>>, N) -> f(R, N - 2)`)
  - guards reading other unchanged parameters
  - `Acc*10 + D`-style dependent loops (stay scalar)
  - the _born-8-wide classifier_ (`<<W:56, ...>>` guards as in `json:string_ascii`)
  - _read-and-sum_

### OPT1.6 remainder: static map shapes and the shared-keys layout

The inline caches cover literal keys; variable keys (maps as dictionaries, luerl's tables) only
scan. Open:

- **Static shapes:** when inference proves a map with exactly known atom keys (the literal or record
  origin, `#{k := V}` facts), the key index follows from the keys' term order: a fixed-offset load
  with no probe. Inference keeps only `map()` for loop parameters such as small_map's `State`
  (callers are joined).
- **One guard per map:** several reads and an update of one map each repeat the boxed-tag and header
  test and probe their own cache.
- **Shared-keys flatmap layout** (moved here from OPT0.5; it touches every map consumer):
  - small maps (≤ 32) as `header, size, keys→tuple, v0..vn`; the sorted-pairs cell stays the
    classic map for literals
  - shape-preserving updates would copy only the values (9 words instead of 13 for 6 keys)
  - a keys-pointer guard would cover every field
  - T2 measured 1.64× on a 2-field fold; wrong position guesses were 1.45× slower, so always guard

### OPT1.7 remainder: more higher-order intrinsics

Census 2026-10-29 (`lists:F(fun` written in the call, otp/luerl/emqx), for the functions without a
loop: zipwith/4 and zipwith3/5 (rare), uniq 4, keymap 1. Open:

- `zipwith/4` and `zipwith3/5` (the `trim` and `pad` modes), `uniq/2`, `keymap/3`, by census.
- Generating the loops from the real `lists` source by cross-module inlining (OPT2.1) instead of
  hand-written loops.

### OPT1.9 remainder: leaves that raise

- Leaves that raise (`error/1`, `throw/1`) stay calls, since inlining loses their stack-trace frame.

### OPT1.12 remainder: tail-modulo-cons

Part 1 builds comprehension and `lists` loop results forward (remembered tail writes, no reverse).
Open: the two front-ends for user functions, on the same tail write.

- **What:** a compiler-level transform (`tail_modulo_cons.md`, default-on in `lukas/erts/tmc`):
  - **Front-end 1:** `[E | self(...)]` body recursion (map, filter, append, comprehensions) becomes
    a destination-passing tail loop. A helper threads `Root` and `Dest`, and
    `set_cons_tail(Dest, New)` fills the hole.
  - **Front-end 2:** `f([H|T], Acc) -> f(T, [g(H)|Acc]); f([], Acc) -> lists:reverse(Acc)` builds
    the list forward and seals it with `lists:reverse(Acc, Root)`. This fires only when `Acc` is
    used solely as the prepend tail and the reverse argument.
- **GC rule (T2):** if the hole cell is not young (`[high_water, HTOP)`), flag a full sweep.
  Clause remembers such cells instead (`CLAUSE_cons_tail_v1`, `docs/runtime-heap.md`): forced
  sweeps made a 1M-element `lists:map` 7% slower than reversing, remembered cells 1%.
- **Measured:**
  - O(1) stack (~5800× less peak stack at 200k elements)
  - front-end 2 builds n cells instead of 2n
  - often ~2× faster than body recursion in the 10k–1M range
  - lists past ~1M elements can regress slightly (repeated full sweeps)
- **Related:** an in-place watermark-guarded `lists:reverse` on a uniquely owned accumulator
  (`erts_internal:rev_inplace/2`).
- **Clause:**
  - Body recursion costs heap frames in Clause's stackless model, so the win is likely larger than
    on BEAM.
  - The cost is observable: shallower stacktraces and `stack_size`. Record it in
    `docs/differences.md`.

## Tier OPT2: possible because Clause compiles whole programs

### OPT2.1 Cross-module inlining

- **What:** this is T2's "single most important" missing lever (`census/opt_landscape.md` P1):
  monomorphic call-site inlining across modules.
  - OTP can reach it only with profiling and deopt.
  - Clause sees every module of a non-upgradable executable at compile time.
- **Options:**
  - inline, or LTO-visible bodies for, `lists`/`maps`/`proplists` helpers and user wrappers
  - turn on `--lto` with the inline transfers (OPT0.1) to get this mostly for free (`--lto` is
    1.00x on 69A today)
- **Limits:**
  - mark modules that need code upgrade as opaque
  - preserve observable stack-trace and `function_clause` semantics; record any divergence in
    `docs/differences.md`
- **Unlocks OPT0.5B:** in-place updates of maps that arrive from callers (`maps:put/3`, accumulator
  parameters) need interprocedural uniqueness or this inlining.

### OPT2.2 Optional: profile-guided specialization through LLVM PGO

- **What:** T2's runtime-profile items, with a static substitute where possible:
  - map-shape monomorphism
  - entry type classes
  - branch weights for block layout
  - monomorphic fun targets
- **Clause:** without a runtime profile, use type inference first, and LLVM instrumentation PGO
  (`-fprofile-generate/use`) for branch weights. This is low priority: T2 measured entry type-class
  speculation as cost-only (827 guards, none of which eliminated anything).

## Measured to have no value (do not build unless new evidence appears)

| Idea                                                                                                                      | T2 finding                                                     | Clause note                                                                                                                                                               |
| ------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Cold-arm pruning / branch-counter dispatch specialization                                                                 | 1.01–1.02×; a 12-clause dispatch costs ~4 ns in T1             | Use branch weights for layout only                                                                                                                                        |
| Inlining for call overhead alone                                                                                          | 0 ± 1 %                                                        | Does not hold for Clause: a call pushes a heap frame (~2.8 ns); leaf inlining (OPT1.9) made a loop calling a leaf 3.5x faster                                             |
| Polymorphic inline caches wider than 2                                                                                    | rarely pays; compiler sites see 20–130+ shapes                 | Monomorphic map cache only                                                                                                                                                |
| General interning of map shapes                                                                                           | measured unnecessary: literal shapes already share the pointer | —                                                                                                                                                                         |
| Escape analysis at scale / PEA                                                                                            | survivors escape; top allocators are inside C BIFs             | Revisit only after OPT2.1 creates pairs                                                                                                                                   |
| Induction-variable strength reduction (beyond binaries and the `maps:fold` pointer walk)                                  | cons walking has no IV                                         | —                                                                                                                                                                         |
| Auto-vectorization beyond SWAR recipes                                                                                    | no measured pool                                               | —                                                                                                                                                                         |
| Unrolling body-recursion loops                                                                                            | flat; serial `get_tl` chain dominates                          | —                                                                                                                                                                         |
| Reimplementing map/binary BIFs in Erlang to inline them                                                                   | moves the cost, does not remove it                             | Make the C++ services fast instead                                                                                                                                        |
| Software prefetch, "home traffic" elimination, GcTest coalescing across unrolled iterations, broad register-pool widening | measured and dropped (PR text; doc 24 unavailable)             | Recheck before attempting                                                                                                                                                 |
| Straight-line GVN outside loops                                                                                           | pool ≈0 on real code                                           | Leave to LLVM                                                                                                                                                             |
| Frameless leaves (OPT0.1A)                                                                                                | —                                                              | Saves a few stores per call; loses the stack-trace entry and `process_info(current_function)` (dropped 2026-10-17)                                                        |
| One heap check per basic block (OPT0.3)                                                                                   | —                                                              | Measured negligible in Clause (dropped 2026-10-17)                                                                                                                        |
| String builder: pieces in a list, one `reserve`, then join (OPTM.6)                                                       | —                                                              | Dropped 2026-10-24: every `+=` site appends to one growing buffer (nothing quadratic), and in a pinned microbench of 2-65536 pieces the builder is 2-10x slower than `+=` |

## Suggested order for Clause

Open steps only, by area:

- **Loops:**
  - OPT1.14 remainder (count_up 1.13x and sum_list 1.30x behind OTP, unpinned 2026-10-29)
  - then the OPT1.3 remainder
- **Binaries:** OPT1.5 remainder.
- **Maps:** OPT1.6 remainder.
- **Lists:** OPT1.12 remainder, then the OPT1.7 remainder together with OPT2.1.
- **Inlining:** OPT1.9 remainder, by measured need.

Runtime steps by 69A impact (worst kernel of each step, pinned 2026-10-21 run; all already ahead of
OTP):

- OPT3.23 remainder (concurrent pairs 3.1x behind; ring 0.71x)
- OPT1.6 remainder (~0.84x)
- OPT3.15 remainder (0.96x)
- OPT3.20 (0.90x)
- OPT3.21 (0.88x)
- OPT1.5 remainder (0.86x)
- OPT3.22 (0.80x)
- OPT3.6 remainder (0.76x)
- term_to_binary remainder (0.70x)
- OPT3.5 remainder (0.67x)
- OPT1.3 remainder (0.63x)

Then the steps with no 69A kernel:

- OPT3.13 and OPT3.14 remainders
- OPT1.7 and OPT1.9 remainders
- OPT2.x

Tier OPT4 (timed on the idle PC 2026-11-23; OPT4.2 to OPT4.5 and OPT4.8 to OPT4.10 are done, see
`20-finished.md`), by remaining ratio:

- OPT4.6 (unicode normal forms 2.7-3.0x, category 1.7x; properties are ahead at 0.93x)
- OPT4.7 (interpreted calls 7.7x of OTP's `erl_eval`)
- OPT4.1 (ETS: `ordered_set` insert 1.5x in order and 2.0x shuffled, `tab2list` 1.5x, `interleaved()` 1.4x,
  `set` insert 1.3x)
- the four-atom-key process dictionary: 158 to 87.6 ms (OTP 51.0, from 3.1x to 1.72x) by making
  `put/2`, `get/1` and `erase/1` direct builtins (2026-11-23; `maps:get/3` too: `map_put_get_30`
  9.5 to 7.1 ms). What is left is `CLAUSE_builtin_call_v1` itself against OTP's inline BIF call.
- OPT4.2 remainder (`maps:update_with` with 8 keys 2.07x), OPT4.3 remainder

**Gate for every item:**

- Run a step-69A benchmark kernel before and after the change.
- Run the differential correctness check against OTP golden output.
- Measure a negative control: a branchy workload must not regress.
