# Implementation Plan: Network Distribution (meta-feature, from plan 30)

**Branch**: `005-network-distribution` | **Date**: 2026-12-08 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `specs/005-network-distribution/spec.md`

## Summary

Close plan 30: a Clause program starts and controls other nodes through OTP's `peer`, `slave` and
`pool` (DIST10b–d), applications fail over and are taken over between nodes through a distributed
application controller (DIST11), and distribution closes with docs and the multi-node goldens on
Windows, Linux and macOS (DIST13). Everything runs on what is already delivered: executable node mode
(`--node`, DIST10a), connections, `rpc`/`erpc`, `global`, ports that spawn programs. The approach is
library work in Erlang (processes and protocols, per the C++/Erlang rule of plan 21), with small
additions to node mode's boot; the runtime and the compiler stay unchanged unless a step proves
otherwise. Details in [research.md](research.md).

## Technical Context

**Language/Version**: Erlang (OTP 29 language) for library modules compiled by `clau`; C++23 only if
node mode's boot needs a runtime change (not expected).

**Primary Dependencies**: delivered distribution modules (`net_kernel`, `erl_distribution`,
`clause_dist*`, `global`, `rpc`/`erpc`), executable node mode (`clause_dist_start`), ports
(`open_port({spawn_executable, ...})`, `{fd, 0, 1}`), `gen_tcp`.

**Storage**: N/A.

**Testing**: golden cases under `tests/fixtures/executables/` run by
`tests/compiler/executables/run.py` with multi-node support (`nodes.py`), goldens generated once
from OTP 29 by `regenerate.py`; interop runs labeled `host_otp`. `dist_` cases are `full_only`
(`areas.cmake`), so each step gates on `ctest -L dist` plus the fast gate; full gate at DIST13.

**Target Platform**: Windows x86-64, Linux x86-64 and ARM, macOS Apple Silicon.

**Project Type**: compiler plus runtime plus Erlang standard library (this feature: library).

**Performance Goals**: a peer boots and answers its first call within OTP's default `wait_boot`
(15 s) on a loaded test run; peer starts are not benchmarked against OTP.

**Constraints**: OTP 29 wire and API compatibility (constitution II); no OTP source copied
(constitution I); test nodes listen on loopback only; each multi-node run uses its own epmd port;
peers started by a test inherit both.

**Scale/Scope**: 3 subtasks of DIST10, 1 of DIST11, closing DIST13; about 4 library modules changed,
1 added (`dist_ac`), 3 new goldens, docs.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Principle | Check | Status |
| --- | --- | --- |
| I. Clean-room, no OTP licensed code | `peer`, `slave`, `pool`, `dist_ac` written from OTP's documentation and observed behavior; wire formats (peer's standard I/O framing, `dist_ac` messages) learned from observations recorded as fixtures, never from OTP sources | Pass |
| II. OTP compatibility | OTP 29 export lists and option checks kept; goldens from OTP; `differences.md` rows for `peer`, `pool`, `application:takeover/2` removed when delivered, new differences recorded | Pass |
| III. Performance | No hot path touched; peer boot time recorded, not gated | Pass (N/A) |
| IV. Black-box verification | Three multi-node goldens exercise real executables and OTP nodes; no unit tests planned | Pass |
| V. Readable, low complexity | New modules split by role (control process, peer side, protocol encoding); Lizard and clang-tidy on any C++ touched | Pass |

No violations; Complexity Tracking is empty.

**Post-design re-check (after Phase 1)**: unchanged, Pass. The contracts keep OTP's API and the
data model adds no observable representation that differs from OTP's.

## Project Structure

### Documentation (this feature)

```text
specs/005-network-distribution/
├── plan.md              # This file
├── research.md          # Phase 0: decisions
├── data-model.md        # Phase 1: processes, states, options
├── quickstart.md        # Phase 1: validation runs
├── contracts/
│   ├── peer.md          # peer API and wire contract
│   ├── slave-pool.md    # slave and pool API
│   ├── dist-applications.md  # distributed applications
│   └── goldens.md       # the three new golden cases
└── tasks.md             # Phase 2 (/speckit-tasks; not created here)
```

### Source Code (repository root)

```text
library/stdlib/
├── peer.erl, peer.terms          # DIST10b/c: control process, peer side, connections
├── slave.erl, slave.terms        # DIST10d
└── pool.erl, pool.terms          # DIST10d: statistic_collector/0
library/kernel/
├── clause_dist_start.erl         # DIST10b: node mode runs -user M's start/0
├── kernel.erl                    # DIST10b: peer_supervision child; DIST11: dist_ac child
├── dist_ac.erl, dist_ac.terms    # DIST11 (new)
├── application_controller.erl    # DIST11: hands distributed applications to dist_ac
└── application.erl               # DIST11: takeover/2, load/2 with nodes, permit/2
compiler/src/driver/library_modules.inc   # DIST11: dist_ac no longer missing
tests/fixtures/executables/
├── dist_peer/                    # DIST10b/c golden
├── dist_slave_pool/              # DIST10d golden
└── dist_applications/            # DIST11 golden
docs/
├── distribution.md               # new sections: Peers, Distributed applications
├── libraries/library.md          # rows for peer, slave, pool, dist_ac
├── executables.md                # node mode: -user
└── differences.md                # rows removed/added
.agents/30-dist.md, 30-finished.md, arch.md, files.md
```

**Structure Decision**: library modules in their OTP application directories (`stdlib` for `peer`,
`slave`, `pool`; `kernel` for `dist_ac`), goldens beside the existing `dist_*` cases, contracts in
`docs/distribution.md`.

## Complexity Tracking

No constitution violations to justify.
