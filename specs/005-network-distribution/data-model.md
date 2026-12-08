# Data Model: Network Distribution (plan 30 closure)

Entities are Erlang processes, their states and the options that configure them. Representations
that programs observe are OTP's.

## Peer control process (DIST10b/c)

- **Fields**: `node` (peer node name or `undefined` without distribution), `connection`
  (`distribution` | `standard_io` | `{Ip, Port}`), `port` (the spawned program, when not detached),
  `state` (below), `options` (start options), `notify` (`{Pid, Tag}` of `wait_boot`).
- **States**: `booting` → `running` → `{down, Reason}`. `booting` → `{down, Reason}` on boot
  timeout or program exit.
- **Transitions**:
  - `booting` → `running`: the peer side reports boot completion.
  - `running` → `{down, Reason}`: connection lost or program exit; then `peer_down` decides:
    `stop` (control process exits normally), `continue` (stays, `get_state/1` returns `{down, R}`),
    `crash` (control process exits with the reason).
  - `stop/1` in any state: applies `shutdown` (`halt`, `close`, timeout, `{Timeout, Node}`).
- **Validation**: OTP's option checks run before any program starts (already implemented).

## Peer start options (`peer:start/1` map)

`name`, `longnames`, `host`, `exec` (`Program` or `{Program, Args}`), `connection`, `args`, `env`,
`wait_boot`, `shutdown`, `peer_down`, `detached`, `post_process_args`. Defaults as OTP 29's
documentation; `exec` defaults to this executable with `--node` (research R1).

## Peer side (node mode with `-user peer`)

- **Boot order**: runtime start → distribution (if named) → `-user M`: `M:start/0` → start
  instructions (`-s`, `-run`).
- **Relay**: registered as `user`; with `detached => false` or an alternative connection, I/O goes
  to the origin's group leader.
- **Origin**: from `-origin`, the node (or address) the peer reports to.

## Slave (DIST10d)

- **Fields**: `host`, `name`, `args`, `link_to` (`self()` for `start_link`, else none), `prog`.
- **Life**: started → running; ends when the master node goes down or `stop/1` is called; a linked
  slave ends when its linker exits.

## Pool (DIST10d)

- **Master state**: `nodes` with their last reported load; ordered for `get_node/0`.
- **Collector**: one `statistic_collector/0` per node, reporting `statistics(run_queue)`
  periodically; a node whose collector stops is removed.

## Distributed application (DIST11)

- **Configuration** (`kernel` parameter `distributed`): a list of `{App, NodeDesc}` or
  `{App, Timeout, NodeDesc}`; `NodeDesc` lists nodes in priority order, a tuple of nodes having
  equal priority. Sync parameters: `sync_nodes_mandatory`, `sync_nodes_optional`,
  `sync_nodes_timeout`.
- **Per-node state of an application**: `loaded` → `running_here` | `running_elsewhere(Node)`;
  `running_here` → `stopping`; permission `permit/2` (`true`/`false`).
- **Transitions**:
  - start: the highest-priority permitted live node starts it with `normal`.
  - failover: the running node goes down; after `Timeout` the next node starts it with
    `{failover, FromNode}`.
  - takeover: a higher-priority node comes up (or `application:takeover/2` is called) and starts it
    with `{takeover, FromNode}`; the old node stops it.
- **Validation**: unknown nodes, an application not listed as distributed and wrong types give
  OTP's errors.
