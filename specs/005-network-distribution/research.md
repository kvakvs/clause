# Research: Network Distribution (plan 30 closure)

Decisions for the open steps DIST10b–d, DIST11 and DIST13. Current state observed 2026-12-08:

- `library/stdlib/peer.erl` (87 lines): option checks, then `not_alive` or `notsup`; `call/4,5`,
  `cast/4`, `send/3`, `stop/1`, `get_state/1`, `random_name/0,1` implemented; `start/1` and
  `start_link/0,1` refused; server callbacks declined.
- `library/stdlib/slave.erl` (60 lines): `start*` exit `not_alive`; `pseudo/1,2`, `relay/1`,
  `stop/1` implemented; protocol functions declined.
- `library/stdlib/pool.erl`: implemented except `statistic_collector/0` (`not_implemented`).
- No `dist_ac`; `application:takeover/2` exits `noproc`.
- Node mode (`--node`, DIST10a) boots, starts distribution, runs `-s`/`-run`; no `-user` handling.
- `init:script_name/0` exists; ports spawn executables and open `{fd, 0, 1}`.
- `differences.md` rows to remove: `peer:start/1` alternative connections (line ~442), `pool`'s
  expected loads (~443), `application:takeover/2` (~204).

## R1. What a peer runs by default

- **Decision**: the default `exec` is this executable (`init:script_name/0`) with `--node` followed
  by the `erl` arguments OTP's `peer` would pass (`-sname`/`-name`, `-setcookie`, `-user peer`,
  `-origin ...`, connection flags, user `args`). An `exec` of `{Program, Args}` runs any program,
  including OTP's `erl`, with the same arguments.
- **Rationale**: node mode already accepts `erl`'s command line, so one argument builder serves
  Clause and OTP peers alike; an OTP origin can start a Clause peer with
  `exec => {Program, ["--node"]}`.
- **Alternatives**: a separate "peer mode" flag (rejected: a second boot path to maintain); requiring
  `erl` on the host (rejected: OTP must not be needed at run time).

## R2. Peer side: `-user M`

- **Decision**: node mode reads `-user M` and calls `M:start/0` after the boot and before the start
  instructions, in place of the default `user` process, as OTP's `user_sup` does. `peer:start/0` is
  the peer side: it connects back to the origin (distribution or alternative connection), registers
  its relay as `user` and reports boot completion.
- **Rationale**: matches OTP's observable boot order; keeps `peer` self-contained.
- **Alternatives**: hard-wiring peer into `clause_dist_start` (rejected: OTP peers would differ).

## R3. Control process

- **Decision**: a control process per peer written from `peer`'s documentation: states `booting`,
  `running`, `{down, Reason}`; `wait_boot` (timeout, `{Pid, Tag}`, `false`), `shutdown` (`halt`,
  `close`, timeout, `{Timeout, MainCoverNode}`), `peer_down` (`stop`, `continue`, `crash`),
  `detached`, `env`, `post_process_args`, `longnames`, `host`; `supervision_child_spec/0` under a
  `peer_supervision` child of `kernel_sup`. Statuses in `peer.terms` move from `refused`/`declined`
  to `implemented`.
- **Rationale**: these options are documented and observable; the gen_server callbacks are exported
  in OTP 29, so they exist with OTP's return shapes.
- **Alternatives**: none sensible; partial options would break callers that pass them.

## R4. Alternative connections (DIST10c)

- **Decision**: `standard_io` over the spawned program's pipes and `{Ip, Port}` over TCP, with OTP's
  framing. The framing (term encoding, OTP's nibble encoding with a CRC on `standard_io`) is learned
  by observing an OTP 29 origin and peer exchanging a fixed sequence of calls, recorded as an owned
  observation fixture, and written anew from that record.
- **Rationale**: an OTP origin with a Clause peer (and the reverse) must interoperate; clean-room
  rule forbids reading OTP's implementation for it.
- **Alternatives**: a Clause-only framing (rejected: breaks interop with OTP peers, Principle II).

## R5. `slave` (DIST10d)

- **Decision**: `slave:start*` start this executable in node mode with OTP's slave command line
  (`-detached -noinput -master Master -s slave slave_start Master Waiter`), wait with
  `wait_for_slave/7`, and the slave side runs `slave_start/1` and `wait_for_master_to_die/2`.
  `start_link` ties the slave's life to the linking process. Remote host starts through `rsh` stay
  as OTP's: they try the configured program and fail as OTP does when it is missing.
- **Rationale**: `slave` is deprecated but still documented and used by older suites.

## R6. `pool`'s statistic collector (DIST10d)

- **Decision**: `statistic_collector/0` runs on every pool node (spawned by `pool:start/1,2` and
  `attach/1`), reports `statistics(run_queue)` to the pool master every few seconds as OTP's does;
  the master orders nodes by the reported load.
- **Rationale**: removes the `pool` row of `differences.md`.

## R7. Distributed applications (DIST11)

- **Decision**: a new `kernel` module `dist_ac`, started by `kernel_sup` when the `distributed`
  kernel parameter is set, owning the distributed applications listed there; it honors
  `sync_nodes_mandatory`, `sync_nodes_optional`, `sync_nodes_timeout`, starts applications with
  `normal`, `{failover, Node}` and `{takeover, Node}` start types, and implements
  `application:takeover/2`, `load/2` with node lists and `permit/2`. `application_controller` hands
  such applications to it. The messages between `dist_ac` processes of different nodes follow OTP's,
  learned by observation (as R4), so Clause and OTP nodes can share a distributed application.
- **Rationale**: removes the `takeover/2` row; mixed clusters are the interop promise of plan 30.
- **Alternatives**: Clause-only `dist_ac` protocol (rejected unless observation proves OTP's protocol
  needs internals Clause cannot reproduce; then a `differences.md` row records it).

## R8. Goldens and test harness

- **Decision**: three multi-node goldens. Nodes that a program starts itself (peers, slaves) are not
  listed in `golden.json`; they inherit `ERL_EPMD_PORT`, `ERL_EPMD_ADDRESS` and the loopback
  `inet_dist_use_interface` through the peer `args`/`env`, and the runner checks that no started
  node survives the run. `host_otp` runs: Clause origin with an OTP `erl` peer; OTP origin with a
  Clause peer; mixed Clause/OTP `dist_applications`.
- **Rationale**: matches the existing harness (`nodes.py`) and its loopback and per-run epmd rules.
- **Alternatives**: listing peers as golden nodes (rejected: the program must start them).

## R9. Closing (DIST13)

- **Decision**: after DIST10 and DIST11, update `docs/distribution.md` (new "Peers" and "Distributed
  applications" sections), library rows and `differences.md`; run the multi-node goldens on macOS
  (Homebrew OTP 29 for `host_otp`); full gate and `check-quality-all`; record in `30-finished.md`.
- **Rationale**: plan 30's own closing criteria.

No open NEEDS CLARIFICATION items remain.
