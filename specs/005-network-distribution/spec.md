# Feature Specification: Network Distribution (meta-feature, from plan 30)

**Feature Branch**: `005-network-distribution`

**Created**: 2026-12-08

**Status**: Draft

**Input**: User description: "Import unfinished todo list steps from .agents/30-dist.md and convert it
into a separate meta-feature which will then contain open subtasks to work on"

**Source plan**: [.agents/30-dist.md](../../.agents/30-dist.md) (delivered behavior summary and
contract decisions stay there; finished work in [30-finished.md](../../.agents/30-finished.md);
contract in [docs/distribution.md](../../docs/distribution.md)).

## Overview

A Clause executable is a distributed Erlang node that interoperates with OTP 29 nodes and other
Clause nodes: connections, messages, monitors, links, remote spawn, `rpc`/`erpc`, `global`, `pg`,
TLS carriers and an executable node mode are done. Left: starting peer nodes, distributed
applications, closing the plan on all platforms, and later optimizations. Subtask codes are kept
for commits (`[plan30] <code>. <title>`).

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Programs start and control peer nodes (Priority: P1)

A developer's program starts copies of itself (or OTP `erl`) as peer nodes, calls them and stops
them, as with OTP's `peer`, `slave` and `pool`.

**Why this priority**: test frameworks and clustered apps start nodes this way.

**Independent Test**: golden `dist_peer` (Clause origin with Clause and OTP peers; OTP origin with a
Clause peer) and golden `dist_slave_pool`.

**Open subtasks**:

- **DIST10b** `peer` over distribution: start/stop/state functions with OTP's options and errors;
  default program is this executable in node mode; peer side with `-user`, `-origin`, detached
  standard I/O relayed to the origin; supervision child spec.
- **DIST10c** `peer`'s alternative connections: `standard_io` (OTP's encoding with CRC) and TCP;
  non-distributed peers; `call`, `cast`, `send`; I/O forwarded to the origin.
- **DIST10d** `slave` and `pool` with OTP's command lines and statistics collector; the `peer` and
  `pool` rows of `differences.md` removed.

**Acceptance Scenarios**:

1. **Given** a Clause program, **When** it starts a peer, calls a function on it and stops it,
   **Then** results and output match OTP's.
2. **Given** an OTP node, **When** it starts a Clause executable as its peer, **Then** the peer
   connects and answers calls.

---

### User Story 2 - Distributed applications fail over (Priority: P2)

An application configured as distributed fails over to a second node and is taken back, as on OTP.

**Independent Test**: golden `dist_applications`.

**Open subtasks**:

- **DIST11** `dist_ac` with the `distributed` environment and node sync settings; failover and
  takeover start types, `application:takeover/2`, `load/2` with nodes, `permit/2`; the
  `differences.md` row removed.

---

### User Story 3 - Distribution closed on every platform (Priority: P2)

**Open subtasks**:

- **DIST13** Docs (`distribution.md`, library rows, `differences.md`) describe delivered behavior;
  macOS runs the multi-node goldens (OTP ones with Homebrew OTP 29); full gate and full quality
  gate. Depends on DIST10 and DIST11.

---

### User Story 4 - Later optimizations (Priority: P3)

Optional, recorded for later: message fragments, the distribution header atom cache, native-record
and priority-signal flags, busy-connection suspension (`dist_buf_busy_limit`, `nosuspend`), and a
cheaper controller read path once sockets support `{active, N}`.

### Edge Cases

- OTP interop cases need host OTP; without it they skip and are recorded as gaps.
- Each multi-node golden uses its own epmd port so cases do not collide.
- A peer that loses its origin stops as OTP's does.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The meta-feature MUST list every open plan 30 step once with its code.
- **FR-002**: Peer, slave, pool and distributed applications MUST behave as OTP 29's, wire- and
  API-compatible with OTP nodes.
- **FR-003**: Each step MUST have a multi-node golden; OTP interop runs labeled `host_otp`.
- **FR-004**: DIST13 MUST run after DIST10 and DIST11.

### Key Entities

- **Node**: a running Clause or OTP program with a name, cookie and connections.
- **Peer**: a node started and controlled by an origin node.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: `dist_peer`, `dist_slave_pool` and `dist_applications` goldens match OTP.
- **SC-002**: All multi-node goldens pass on Windows, Linux and macOS (or each missing host is a
  recorded gap).
- **SC-003**: No distribution row remains in `differences.md` for `peer`, `pool` or
  `application:takeover/2`.

## Assumptions

- Host OTP 29 is available for interop runs on at least one platform.
- Later optimizations are not part of closing the plan.
