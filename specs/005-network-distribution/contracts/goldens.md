# Contract: golden cases (DIST10, DIST11)

Each case is a directory under `tests/fixtures/executables/` with a program and `golden.json`, in
the multi-node format of `docs/distribution.md#testing`. Expected stdout and exit statuses come
from OTP 29 (`regenerate.py`), generated once.

## `dist_peer` (DIST10b, grows in DIST10c)

- Runs:
  1. Clause origin starts two Clause peers over distribution, calls each, stops them.
  2. `host_otp`: Clause origin starts an OTP `erl` peer (`exec => Erl`).
  3. `host_otp`: OTP origin starts the Clause program with `exec => {Program, ["--node"]}`.
  4. (DIST10c) `standard_io` and TCP peers, a non-distributed peer, `cast/4`, `send/3`, peer I/O
     printed through the origin.
  5. Option errors and `wait_boot` timeout as OTP reports them.
- Each successful node prints `dist_peer: ok` last.

## `dist_slave_pool` (DIST10d)

- Clause master starts two slaves, `rpc` to each, stops one, master exit ends the other; `pool`
  of three nodes distributes `pspawn/3` by reported load (output sorted, loads masked).

## `dist_applications` (DIST11)

- Three nodes share a distributed application `dapp` with priorities `[a, {b, c}]`: it starts on
  `a`; `a` halts; it fails over to `b` or `c` (`{failover, a}`); `a` restarts and takes it back
  (`{takeover, ...}`); `application:takeover/2` moves it explicitly. `host_otp` run with one OTP
  node among the three.

## Rules

- Started peers and slaves inherit the run's epmd port, loopback address and cookie; the runner
  fails the case if any started node is still alive after the run.
- No sleeps: programs wait for `nodeup`/`nodedown` and application start messages.
