# Quickstart: validating the distribution closure

Run from a shell set up as `AGENTS.md`'s Windows toolchain section describes (`vcvars64.bat`, LLVM
on `PATH`), on a configured `build/debug` with compiler, runtime and tests enabled. OTP 29 on the
host is needed only for `host_otp` runs.

## 1. Golden cases of this feature

```text
ctest --test-dir build/debug -R "executables_dist_(peer|slave_pool|applications)" --output-on-failure
```

Expected: every run passes; without host OTP the `host_otp` runs report as skipped.

## 2. All distribution goldens (regression)

```text
ctest --test-dir build/debug -L dist -j 6 --output-on-failure
```

Expected: no failure in existing `dist_*` cases (connect, signals, rpc, global, pg, tls, node mode).

## 3. Manual peer check

Build a program calling `peer:start(#{name => peer:random_name()})`, then
`peer:call(Pid, erlang, node, [])` and `peer:stop(Pid)`:

```text
clau --entry demo:main -o demo.exe demo.erl
demo.exe --sname origin
```

Expected: prints the peer's node name; no `demo.exe` process is left afterwards.

## 4. Library and differences checks

- `peer.terms`, `slave.terms`, `pool.terms` have no `refused`/`declined` entries left except
  those `contracts/` keep; `dist_ac` is no longer in the missing-module catalog.
- `docs/differences.md` has no `peer` alternative-connection, `pool` load or
  `application:takeover/2` row.

## 5. Closing gate (DIST13)

- Full gate (`ctest --preset debug -j <N>`) and `cmake --build build/debug --target
  check-quality-all` on Windows; multi-node goldens on Linux x86-64 and on macOS (`run-macos.sh`,
  Homebrew OTP 29 for `host_otp`). Record each host's result, or the missing host as a gap.
