# Tasks: Network Distribution (meta-feature, from plan 30)

**Input**: Design documents from `specs/005-network-distribution/`

**Prerequisites**: [plan.md](plan.md), [spec.md](spec.md), [research.md](research.md),
[data-model.md](data-model.md), [contracts/](contracts/), [quickstart.md](quickstart.md)

**Tests**: Included. The spec requires a multi-node golden per step (FR-003) and the constitution
requires black-box coverage (Principle IV): goldens, not unit tests.

**Organization**: Tasks are grouped by user story. Plan 30 step codes (DIST10b, ...) are kept; each
step ends in one commit `[plan30] <code>. <title>` after its gate.

## Format: `[ID] [P?] [Story] Description`

- **[P]**: Can run in parallel (different files, no dependencies)
- **[Story]**: User story from spec.md (US1–US3)

## Gate of every step (applies to each commit below)

`check-quality` on changed files first, then `ctest -L dist` (the `dist_` goldens are `full_only`)
and the fast gate, then erlfmt on changed `.erl`/`.terms`, clang-format on any C++. Library-only
steps run the `dist` area first (AGENTS.md testing strategy).

---

## Phase 1: Setup

**Purpose**: Observation tooling and fixture skeletons shared by the stories.

- [ ] T001 Create an OTP observation script that runs an OTP 29 origin and peer (distribution, `standard_io`, TCP) and two OTP nodes sharing a distributed application, logging the bytes and messages exchanged, in `tests/compiler/executables/observe_dist.escript` (host OTP only; never run by CTest)
- [ ] T002 [P] Create the golden case skeletons (program stub printing `<name>: ok`, empty `golden.json` with `nodes`) in `tests/fixtures/executables/dist_peer/`, `tests/fixtures/executables/dist_slave_pool/`, `tests/fixtures/executables/dist_applications/`
- [ ] T003 [P] Add a runner check that fails a multi-node run when a node started by the program (peer or slave) is still alive after the run, in `tests/compiler/executables/nodes.py` and `tests/compiler/executables/run.py` (contracts/goldens.md, Rules)

---

## Phase 2: Foundational

**Purpose**: Node mode's peer entry, needed by `peer` and `slave` alike.

- [ ] T004 Implement `-user M` in node mode: call `M:start/0` after the boot and before `-s`/`-run` (data-model.md Peer side.Boot order) in `library/kernel/clause_dist_start.erl`
- [ ] T005 Document `-user` in the node mode section of `docs/executables.md#node-mode` and extend the `dist_node_mode` golden with a `-user` run in `tests/fixtures/executables/dist_node_mode/`

**Checkpoint**: A program started with `--node -user M` runs `M:start/0` first; `ctest -L dist` green.

---

## Phase 3: User Story 1 - Programs start and control peer nodes (Priority: P1) 🎯 MVP

**Goal**: `peer`, `slave` and `pool` start and control nodes as on OTP 29 (DIST10b, DIST10c, DIST10d).

**Independent Test**: `ctest -R "executables_dist_(peer|slave_pool)"`; with host OTP the
`host_otp` runs (OTP peer from Clause, Clause peer from OTP) pass too.

### DIST10b. `peer` over distribution

- [ ] T006 [US1] Record the OTP 29 command line a peer receives and the boot handshake over distribution with T001 into `tests/fixtures/executables/dist_peer/data/observed_distribution.terms`
- [ ] T007 [US1] Write the `dist_peer` golden runs 1, 2, 3 and 5 (Clause peers, OTP `erl` peer, OTP origin with `exec => {Program, ["--node"]}`, option errors and `wait_boot` timeout) per contracts/goldens.md in `tests/fixtures/executables/dist_peer/dist_peer.erl` and `golden.json`; generate stdout with `tests/compiler/executables/regenerate.py`
- [ ] T008 [US1] Build the peer command line (default exec this executable with `--node`, OTP's argument spelling, `post_process_args` last; data-model.md Peer start options.exec, Peer start options.post_process_args) in `library/stdlib/peer.erl`
- [ ] T009 [US1] Implement the control process with OTP's gen_server callbacks and the state machine (data-model.md Peer control process.state, Peer control process.notify; options `wait_boot`, `shutdown`, `peer_down`, `detached`, `env`, `longnames`, `host` per data-model.md Peer start options) in `library/stdlib/peer.erl`
- [ ] T010 [US1] Implement the peer side `peer:start/0`: connect to the origin (data-model.md Peer side.Origin), register the relay as `user` (data-model.md Peer side.Relay), report boot, in `library/stdlib/peer.erl`
- [ ] T011 [US1] Add `start_supervision/0`, `init_supervision/2`, `supervision_child_spec/0` and the `peer_supervision` child in `library/stdlib/peer.erl` and `library/kernel/kernel.erl`
- [ ] T012 [US1] Move the DIST10b functions from `refused`/`declined` to `implemented` per contracts/peer.md in `library/stdlib/peer.terms`
- [ ] T013 [US1] Document peers (default exec, `-user`, I/O relay, differences found) in a new "Peers" section of `docs/distribution.md` and the `peer` row of `docs/libraries/library.md`; gate and commit `[plan30] DIST10b. peer over distribution`

### DIST10c. `peer`'s alternative connections

- [ ] T014 [US1] Record the OTP 29 `standard_io` (nibble encoding, CRC) and TCP framing of a fixed call/cast/send/I-O sequence with T001 into `tests/fixtures/executables/dist_peer/data/observed_alternative.terms`
- [ ] T015 [US1] Add `dist_peer` run 4 (`standard_io` and TCP peers, non-distributed peer, `cast/4`, `send/3`, peer I/O through the origin) in `tests/fixtures/executables/dist_peer/`; regenerate from OTP
- [ ] T016 [US1] Implement the framing encoder/decoder written from the T014 record (data-model.md Peer control process.connection) in a helper section of `library/stdlib/peer.erl`
- [ ] T017 [US1] Implement `standard_io` over the spawned program's port and `{Ip, Port}` over `gen_tcp`, plus non-distributed peers (data-model.md Peer control process.node, `undefined` without distribution) in `library/stdlib/peer.erl`
- [ ] T018 [US1] Route `call/4,5`, `cast/4`, `send/3` and forwarded I/O requests over the alternative connections in `library/stdlib/peer.erl`
- [ ] T019 [US1] Remove the `peer:start/1` alternative-connection row from `docs/differences.md`, update `library/stdlib/peer.terms` and `docs/distribution.md`; gate and commit `[plan30] DIST10c. peer's alternative connections`

### DIST10d. `slave` and `pool`

- [ ] T020 [P] [US1] Write the `dist_slave_pool` golden (two slaves, `rpc`, `stop/1`, master exit ends the other; three-node `pool` with `pspawn/3`, loads masked) per contracts/goldens.md in `tests/fixtures/executables/dist_slave_pool/`; regenerate from OTP
- [ ] T021 [US1] Implement `slave:start/1,2,3,5` and `start_link/1,2,3` with OTP's slave command line in node mode, `wait_for_slave/7` (data-model.md Slave.args, Slave.prog, Slave.link_to) in `library/stdlib/slave.erl`
- [ ] T022 [US1] Implement the slave side `slave_start/1` and `wait_for_master_to_die/2` (data-model.md Slave.Life) in `library/stdlib/slave.erl`
- [ ] T023 [US1] Implement `statistic_collector/0` and load-ordered node choice (data-model.md Pool.Master state, Pool.Collector) in `library/stdlib/pool.erl`
- [ ] T024 [US1] Update `library/stdlib/slave.terms` and `library/stdlib/pool.terms` per contracts/slave-pool.md; remove the `pool` row from `docs/differences.md`; update `docs/libraries/library.md`; gate and commit `[plan30] DIST10d. slave and pool`

**Checkpoint**: DIST10 done: record DIST10b–d in `.agents/30-finished.md` and remove DIST10 from `.agents/30-dist.md`.

---

## Phase 4: User Story 2 - Distributed applications fail over (Priority: P2)

**Goal**: DIST11, distributed applications with failover and takeover as on OTP 29.

**Independent Test**: `ctest -R executables_dist_applications`; with host OTP its mixed-node run.

- [ ] T025 [US2] Record the messages between two OTP 29 nodes' `dist_ac` processes (start, failover, takeover, permit) with T001 into `tests/fixtures/executables/dist_applications/data/observed_dist_ac.terms`
- [ ] T026 [US2] Write the `dist_applications` golden (three nodes, `[a, {b, c}]`, failover, takeover, `application:takeover/2`, `host_otp` run with one OTP node) per contracts/goldens.md in `tests/fixtures/executables/dist_applications/`; regenerate from OTP
- [ ] T027 [US2] Create `dist_ac` with its `.terms` export list: configuration parsing and sync-node waiting (data-model.md Distributed application.Configuration) in `library/kernel/dist_ac.erl` and `library/kernel/dist_ac.terms`
- [ ] T028 [US2] Implement the per-node application states and the start, failover and takeover transitions with OTP's start types and inter-node messages from the T025 record (data-model.md Distributed application.Per-node state, Distributed application.Transitions) in `library/kernel/dist_ac.erl`
- [ ] T029 [US2] Start `dist_ac` from `kernel_sup` when `distributed` is set and hand distributed applications to it from the application controller in `library/kernel/kernel.erl` and `library/kernel/application_controller.erl`
- [ ] T030 [US2] Implement `application:takeover/2`, `load/2` with nodes and `permit/2` across nodes with OTP's errors (data-model.md Distributed application.Validation) in `library/kernel/application.erl` and `library/kernel/application_controller.erl`
- [ ] T031 [US2] Remove `dist_ac` from the missing-module catalog in `compiler/src/driver/library_modules.inc`
- [ ] T032 [US2] Remove the `application:takeover/2` row from `docs/differences.md`; add a "Distributed applications" section to `docs/distribution.md` and update `docs/libraries/library.md#applications`; gate and commit `[plan30] DIST11. Distributed applications`; record in `.agents/30-finished.md`

**Checkpoint**: DIST11 done; US1 goldens still green.

---

## Phase 5: User Story 3 - Distribution closed on every platform (Priority: P2)

**Goal**: DIST13; depends on Phases 3 and 4.

**Independent Test**: quickstart.md sections 1–5 pass on each available host.

- [ ] T033 [US3] Review `docs/distribution.md`, `docs/libraries/library.md` and `docs/differences.md` against delivered behavior (contracts/peer.md, contracts/slave-pool.md, contracts/dist-applications.md)
- [ ] T034 [US3] Run the full gate (`ctest --preset debug`) and `check-quality-all` on Windows; record results in `docs/validation.md` and `.state/runs.md`
- [ ] T035 [P] [US3] Run the multi-node goldens on Linux x86-64 (WSL) and record the result in `.agents/30-dist.md` DIST13
- [ ] T036 [P] [US3] Run the multi-node goldens on macOS Apple Silicon with `run-macos.sh` (Homebrew OTP 29 for `host_otp`); record the result, or the missing host as a gap, in `.agents/30-dist.md` DIST13
- [ ] T037 [US3] Commit `[plan30] DIST13. Close distribution`; move DIST13 to `.agents/30-finished.md` and update `.agents/arch.md`, `.agents/files.md`

---

## Phase 6: Polish & Cross-Cutting Concerns

- [ ] T038 [P] Record any difference from OTP found during US1–US2 (peer I/O, slave remote hosts, dist_ac mixed clusters) in `docs/differences.md`
- [ ] T039 [P] After a gate run, check the new goldens' cost in `build/debug/Testing/Temporary/CTestCostData.txt`; cut their sizes if any is costly and confirm they stay `full_only` in `tests/compiler/executables/areas.cmake`
- [ ] T040 Update this meta-feature's status in `specs/005-network-distribution/spec.md` (US4 later optimizations stay in `.agents/30-dist.md#later`)

User Story 4 (later optimizations) has no tasks: the spec keeps it out of closing plan 30.

---

## Dependencies & Execution Order

- **Setup (T001–T003)** → **Foundational (T004–T005)** → **US1 (T006–T024)** and **US2 (T025–T032)** → **US3 (T033–T037)** → **Polish**.
- US1 and US2 are independent after Phase 2 (US2 needs no peers: its golden lists its three nodes).
- Inside US1: DIST10b (T006–T013) → DIST10c (T014–T019); DIST10d (T020–T024) needs only Phase 2
  and may run alongside DIST10b in another working copy, but commits stay one step at a time.
- Within a step: observation record → golden → implementation → status/docs → gate and commit.

## Parallel Opportunities

- T002 and T003 (different files).
- T020 (the `dist_slave_pool` golden) alongside DIST10b work.
- T035 and T036 on different hosts.
- T038 and T039.
- Heavy jobs (builds, gates) still run one at a time (CPU budget in AGENTS.md).

### Parallel example: User Story 1

```text
Working copy A: T006 → T013 (DIST10b), then T014 → T019 (DIST10c)
Working copy B: T020 → T024 (DIST10d)
```

## Implementation Strategy

- **MVP**: Phases 1–2 and DIST10b (T001–T013): a Clause program starts, calls and stops Clause and
  OTP peers over distribution. Validate with the `dist_peer` golden, commit, stop if needed.
- **Increments**: DIST10c → DIST10d → DIST11, each a commit with its golden green and `ctest -L dist`
  unchanged elsewhere.
- **Close**: DIST13 once every increment is in, on every available host.
