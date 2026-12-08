# Contract: `peer` (DIST10b, DIST10c)

The API is OTP 29's documented `peer` module; this file lists what changes status and the
observable rules Clause adds. Statuses are those of `library/stdlib/peer.terms`.

## Functions

| Function | Today | After | Step |
| --- | --- | --- | --- |
| `start/1`, `start_link/0,1` (distribution) | refused (`not_alive` / `notsup`) | implemented | DIST10b |
| `start/1`, `start_link/1` with `connection => standard_io` or `{Ip, Port}` | `notsup` | implemented | DIST10c |
| `stop/1`, `get_state/1`, `random_name/0,1` | implemented | unchanged, now over real peers | DIST10b |
| `call/4,5`, `cast/4`, `send/3` | implemented | also over alternative connections | DIST10c |
| `start/0` (peer side) | declined | implemented: the `-user peer` entry | DIST10b |
| `init/1`, `handle_*`, `terminate/2`, `system_*` | declined | implemented with OTP's return shapes | DIST10b |
| `start_supervision/0`, `init_supervision/2`, `supervision_child_spec/0` | declined | implemented; `kernel_sup` child `peer_supervision` | DIST10b |

## Results and errors

- `start/1` returns `{ok, Pid}` or `{ok, Pid, Node}` as OTP; failures exit/return OTP's reasons
  (`timeout` on `wait_boot`, `{exit_status, N}`, `not_alive` when distribution is required and
  absent, option errors as today).
- `get_state/1`: `booting | running | {down, Reason}`.

## Command line given to the peer program

- Clause default: `<this executable> --node <erl arguments>`.
- `<erl arguments>`: node name flag, `-setcookie` (origin's cookie), `-user peer`, `-origin <...>`,
  connection flags, then the user's `args`; `post_process_args` applied last. The exact argument
  spelling is OTP's, verified by an OTP origin starting a Clause peer.

## Wire contract (alternative connections)

- `standard_io` and TCP carry OTP's peer framing, recorded from OTP 29 as an owned observation
  fixture under `tests/fixtures/executables/dist_peer/data/`. Clause's implementation is written
  from that record and must interoperate in both directions.

## Node mode addition

- `--node ... -user M`: `M:start/0` runs after the boot, before `-s`/`-run` (documented in
  `docs/executables.md#node-mode`).
