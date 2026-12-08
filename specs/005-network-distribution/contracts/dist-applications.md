# Contract: distributed applications (DIST11)

As OTP 29's documented `application` module and `kernel` configuration.

## Configuration (kernel parameters)

- `distributed = [{App, [Timeout,] NodeDesc}]`, `NodeDesc = [Node | {Node, ...}]`.
- `sync_nodes_mandatory`, `sync_nodes_optional`, `sync_nodes_timeout`: at boot the node waits for
  them as OTP does; a missing mandatory node stops the boot with OTP's error.
- Given through `--config`/`sys.config`, `--env kernel distributed ...` or the manifest.

## Functions

| Function | Today | After |
| --- | --- | --- |
| `application:takeover/2` | exits `noproc` | moves a running distributed application here, start type `{takeover, Node}` |
| `application:load/2` with a node list | as OTP without `dist_ac` | loads it as distributed over the given nodes |
| `application:permit/2` | local only | permission honored across nodes |
| `application:start/1,2` of a distributed application | local start | started on the chosen node only |

- Callback start types: `normal`, `{failover, Node}`, `{takeover, Node}`.
- `application:which_applications/0` on a node lists only applications running there.

## Process

- New `kernel` module `dist_ac`, a `kernel_sup` child when `distributed` is set; its messages to
  other nodes' `dist_ac` follow OTP's (observed and recorded, research R7).

## Differences removed

- `docs/differences.md`: the `application:takeover/2` row.
