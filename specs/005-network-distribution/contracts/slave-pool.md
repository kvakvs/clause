# Contract: `slave` and `pool` (DIST10d)

APIs are OTP 29's documented `slave` and `pool`.

## `slave` (`library/stdlib/slave.terms`)

| Function | Today | After |
| --- | --- | --- |
| `start/1,2,3,5`, `start_link/1,2,3` | refused (`exit(not_alive)`) | implemented: this executable in node mode with OTP's slave command line |
| `slave_start/1`, `wait_for_slave/7`, `wait_for_master_to_die/2` | declined | implemented (protocol) |
| `pseudo/1,2`, `relay/1`, `stop/1` | implemented | unchanged |

- Results: `{ok, Node}` or `{error, Reason}` with OTP's reasons (`timeout`, `no_rsh`,
  `{already_running, Node}`).
- A slave ends when its master node goes down; a `start_link` slave also when the linker exits.
- Starting on another host uses the configured remote shell as OTP does; without one the result is
  OTP's `no_rsh`.

## `pool` (`library/stdlib/pool.terms`)

| Function | Today | After |
| --- | --- | --- |
| `statistic_collector/0` | declined (`not_implemented`) | implemented |
| others | implemented | loads now come from collectors |

- `pool:start/1,2` starts slave nodes and a collector on each; `get_node/0` returns the node with
  the lowest reported load; `get_nodes_and_load/0` reports collector values.

## Differences removed

- `docs/differences.md`: the `pool` expected-loads row and the `peer` alternative-connection row
  (with DIST10c).
