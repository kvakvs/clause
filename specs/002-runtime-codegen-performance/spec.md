# Feature Specification: Runtime and Generated-Code Performance (meta-feature, from plan 20)

**Feature Branch**: `002-runtime-codegen-performance`

**Created**: 2026-12-08

**Status**: Draft

**Input**: User description: "Import unfinished todo list steps from .agents/20-opt.md and convert it
into a separate meta-feature which will then contain open subtasks to work on"

**Source plan**: [.agents/20-opt.md](../../.agents/20-opt.md) (measurements, profiles, T2 references
and invariants stay there; finished work in [20-finished.md](../../.agents/20-finished.md),
rejections in [00-reject.md](../../.agents/00-reject.md)).

## Overview

Programs compiled by Clause must run as fast as or faster than the same programs on Erlang/OTP's
JIT, on every benchmark kernel (constitution Principle III). Clause started plan 20 at 20.2x slower
than OTP by geomean and is now 1.28x ahead, but individual kernels and paths outside the benchmark
set are still behind. This meta-feature holds the open optimization steps. Subtask codes
(`OPT<tier>.<n>`) are kept for commits (`[plan20] <code>. <title>`).

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Library paths no longer far behind OTP (Priority: P1)

A developer's program that leans on Unicode normalization, interpreted modules, ETS or small-map
updates runs within OTP's time, not several times slower.

**Why this priority**: these are the largest remaining ratios (up to 7.7x), found in real tests.

**Independent Test**: time each kernel of `benchmarks/bench_paths.erl` on the Release runtime,
pinned to performance cores, against OTP in the same run.

**Open subtasks** (by remaining ratio):

- **OPT4.6** Unicode normal forms (2.7-3.0x) and `category/1` (1.7x): calls through funs, the
  decomposition, atom lookups.
- **OPT4.7** Interpreted calls (7.7x of OTP's evaluator): restructure the evaluator (operators
  without the handler, bindings and module images in its state).
- **OPT4.1** ETS: ordered inserts (1.5-2.0x), `tab2list` (1.5x), interleaved portions (1.4x), set
  inserts (1.3x): the object store (pooled blocks or objects in index nodes).
- Process dictionary with few atom keys (1.72x): the builtin call itself.
- **OPT4.2 remainder** `maps:update_with/3` on an 8-key map (2.07x): the fun call path.
- **OPT4.3 remainder** `mnesia_remote_dirty` with an OTP node: time its phases first.

**Acceptance Scenarios**:

1. **Given** a kernel behind OTP, **When** its step lands, **Then** the pinned Release timing is
   recorded before and after, with OTP in the same run.
2. **Given** a step whose kernel is already ahead of OTP when first timed, **When** measured,
   **Then** it closes with that number and no code change.

---

### User Story 2 - Every benchmark kernel ahead of OTP (Priority: P1)

The step-69A benchmark report shows every kernel at or below OTP's time, with the slowest ones
improved first.

**Why this priority**: the project goal is to beat OTP everywhere; kernels already ahead still own
steps, ranked lower.

**Independent Test**: full pinned 69A run against OTP; per-kernel ratio table.

**Open subtasks** (runtime, by 69A impact):

- **OPT3.23 remainder** Message signals: per-process signal locks (16 concurrent pairs 3.1x behind
  OTP), process setup cost, call round trips (monitor/demonitor).
- **OPT3.15 remainder** Owned map loop parameters for `maps:put/3` in tail loops.
- **OPT3.20** Collector: long-lived churn, grow/shrink, full collections of large live heaps.
- **OPT3.21** `list_to_tuple` (unprofiled).
- **OPT3.22** Sockets: UDP round trip, TCP echo and connect.
- **OPT3.6 remainder** Binary append: sub-binary cells and growth service.
- **term_to_binary remainder** codec and page faults.
- **OPT3.5 remainder** Short processes: picks and slice ends, child collections.
- File kernels (read_file page faults, small_files OS-bound): cache of large freed buffers.

**Open subtasks** (static compiler, OPT1):

- **OPT1.14 remainder** Header reset and reductions in self loops and merged cycles.
- **OPT1.3 remainder** Range-proven overflow elimination, wider guard fusion (AND masks),
  integer-only operands, proofs for comparisons and shifts.
- **OPT1.5 remainder** More byte-scan shapes (literal bytes, other parameters, 8-wide classifiers,
  read-and-sum), adaptive probe, long runs.
- **OPT1.6 remainder** Static map shapes, one guard per map, shared-keys small-map layout.
- **OPT1.12 remainder** Tail-modulo-cons front-ends for user functions (observable: shallower stack
  traces, recorded in `differences.md`).

**Acceptance Scenarios**:

1. **Given** the pinned 69A run, **When** a step lands, **Then** its kernel improves and a branchy
   negative-control workload does not regress.
2. **Given** an optimization, **When** the differential check against OTP golden output runs,
   **Then** results, error terms and output order are unchanged.

---

### User Story 3 - Real programs beyond the benchmark set (Priority: P2)

Real Erlang programs (luerl, json, emqx-style code) gain from optimizations no 69A kernel shows.

**Open subtasks**:

- **OPT3.13 remainder** More quick builtins (`lists:reverse/2`, `'--'/2`, binary module), faster
  `list_to_atom`.
- **OPT3.14 remainder** Atom ordering as a word compare; compound keys holding atoms.
- **OPT1.7 remainder** More higher-order intrinsics by census (`zipwith/4`, `zipwith3/5`, `uniq/2`,
  `keymap/3`).
- **OPT1.9 remainder** Leaves that raise, by measured need.
- **OPT2.1** Cross-module inlining of whole-program executables (modules needing upgrade stay
  opaque; stack-trace and `function_clause` semantics preserved).
- **OPT2.2** (optional) Profile-guided specialization through LLVM PGO.

### Edge Cases

- A ratio near 1.0x is confirmed with interleaved pinned runs of the kernel alone before building.
- An optimization that changes observable behavior (stack depth, ordering) is either rejected or
  recorded in `differences.md` before it lands.
- An idea in the "measured to have no value" table is not built without new evidence.
- Measurements on Debug builds or a loaded machine are treated as weak evidence and re-timed.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The meta-feature MUST list every open plan 20 step once with its code and owning
  kernels (detail kept in the source plan).
- **FR-002**: Each step MUST start by profiling or timing its kernel on the Release runtime pinned
  to performance cores, against OTP.
- **FR-003**: Each step MUST record before/after timings and a negative control; a step that removes
  no work is rejected into `00-reject.md` with its measurement.
- **FR-004**: Optimizations MUST NOT change observable Erlang semantics (constitution Principle II).
- **FR-005**: Each finished step MUST be committed alone (`[plan20] <code>. <title>`) and recorded
  in `20-finished.md` with its hash and headline speedup.

### Key Entities

- **Kernel**: a benchmark program measuring one path; has Clause time, OTP time and ratio.
- **Subtask**: an open optimization step owning one or more kernels.
- **Measurement record**: pinned timing run with revision, medians and the OTP reference.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Every 69A kernel runs at or below OTP's time (ratio ≤ 1.00x) in a pinned run.
- **SC-002**: Every `bench_paths` kernel runs within 1.5x of OTP, and none of OPT4.6/OPT4.7 stays
  above 2x.
- **SC-003**: 16 concurrent message pairs run no slower than OTP.
- **SC-004**: No differential golden against OTP changes because of an optimization.

## Assumptions

- Timing uses the hybrid dev host pinned to P-cores, as the source plan describes.
- The source plan file stays the home of profiles and T2 reference numbers.
- Steps of tier OPT2 depend on whole-program builds and may be reordered by measured need.
