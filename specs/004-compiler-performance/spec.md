# Feature Specification: Compiler Performance (meta-feature, from plan 22)

**Feature Branch**: `004-compiler-performance`

**Created**: 2026-12-08

**Status**: Draft

**Input**: User description: "Import unfinished todo list steps from .agents/22-opt-compiler.md and
convert it into a separate meta-feature which will then contain open subtasks to work on"

**Source plan**: [.agents/22-opt-compiler.md](../../.agents/22-opt-compiler.md) (workloads,
measuring method and profile shares stay there; finished work in
[22-finished.md](../../.agents/22-finished.md)).

## Overview

`clau` must compile large real multi-module projects quickly. Whole-program type inference was the
main cost; it is now bounded (W5a 100 s → 3.7 s) without precision loss. Code generation is now the
larger share of an executable build (W2: 39 s). This meta-feature holds the open steps. Subtask
codes are kept for commits (`[plan22] <code>. <title>`).

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Faster executable builds (Priority: P1)

A developer building an optimized executable of a ~100-module project waits noticeably less.

**Why this priority**: code generation now dominates the W2 build.

**Independent Test**: W2 build timed against the baseline `clau`, interleaved runs; the built
program runs unchanged.

**Open subtasks**:

- **LLVM.2 (rest)** Cap the size of one tail-call cycle function (fall back to frame transfers for
  huge cycles such as yecc's `yeccpars1/5`), then fuse optimize and emit per module, destroy
  finished modules off the main thread; consider parallelizing `lower`.

**Acceptance Scenarios**:

1. **Given** W2, **When** built with the new and the baseline compiler, **Then** wall time drops by
   at least 3% and the executable's output is identical.

---

### User Story 2 - Cheaper inference with identical results (Priority: P2)

A developer's type output is byte-identical while inference takes less time.

**Independent Test**: `--print-types` byte-identical on W5a, W1, W3, W6; deterministic counters and
medians recorded.

**Open subtasks**:

- **OPTC.F part 2** Keep each call's argument facts; re-read only calls whose caller was walked.
- **INS.4 + OPTC.E** Count re-analysis and instantiation per component; then fix the `yystate`
  (W5b) and re-analysis fan-out outliers.
- **CONV.5** (deprioritized) Harder fact caps on recursive results.
- **OPTC.C compact names** (deprioritized) Ids instead of strings for names.
- **Later** Parallel inference of independent components at one call-graph level.

---

### User Story 3 - Compiler never crashes (Priority: P2)

**Open subtasks**:

- **BUG.1** Rare access violation (~1 in 100 W5r runs): loop a Debug or sanitizer build and review
  node references held across interning.
- Side finding: inline `ast::Module::expression` if the scope widens beyond plan 22's files.

### Edge Cases

- Wall-time differences under 3% (or under 5% without aligned builds) do not count as gains.
- Convergence changes that widen types must be reviewed and re-recorded with the expectations, never
  silently.
- Soundness: a fact may become wider, never narrower, than the correct result.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The meta-feature MUST list every open plan 22 step once with its code.
- **FR-002**: Pure performance steps MUST keep type output byte-identical on the reference
  workloads.
- **FR-003**: Each step MUST record deterministic counters and medians against the baseline
  compiler.
- **FR-004**: Plan 22 work MUST NOT touch the runtime or the ABI.
- **FR-005**: Instrumentation MUST be opt-in and cost at most one predictable branch when off.

### Key Entities

- **Workload**: a named compile command (W1–W6) with its measured stages.
- **Counter**: deterministic inference metric (passes, work steps, joins, rounds, walks).

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: W2 optimized build wall time is lower than the recorded 39.2 s baseline on the same
  host.
- **SC-002**: W5a inference stays at or below 10 s with byte-identical type output.
- **SC-003**: 1000 consecutive W5r runs complete without a crash.

## Assumptions

- Measurements run on the Release bench build, quiet machine, P-cores.
- Workload projects that live in the scratch area are recreated from the source plan's recipes.
