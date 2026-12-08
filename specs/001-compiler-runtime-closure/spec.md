# Feature Specification: Compiler and Runtime Closure (meta-feature, from plan 11)

**Feature Branch**: `001-compiler-runtime-closure`

**Created**: 2026-12-08

**Status**: Draft

**Input**: User description: "Import unfinished todo list steps from .agents/11-plan.md and convert it
into a separate meta-feature which will then contain open subtasks to work on"

**Source plan**: [.agents/11-plan.md](../../.agents/11-plan.md) (full step text, evidence and
history stay there; finished work in [11-finished.md](../../.agents/11-finished.md)).

## Overview

Plan 11 is the general plan that takes Clause from "most Erlang programs compile and run" to a
closed, validated and documented release boundary. Everything delivered so far is recorded in
`11-finished.md`. This meta-feature holds only the open steps, grouped into workstreams. Each
subtask keeps its original step code so commits (`[plan11] <code>. <title>`) and older links stay
traceable.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Large projects compile in predictable time (Priority: P1)

A developer compiles a large real project (luerl, parser-generated modules) and type inference
settles instead of running to its round caps and widening everything to "any term".

**Why this priority**: compile time on real projects is the first thing every user meets; the
luerl build once spent 330 s of 399 s in inference.

**Independent Test**: run the luerl project build and the `inference_parsers` fixture; compare
inference time, pass count and settled types against the recorded baseline.

**Open subtasks**:

- **CLAU1** Widen integers inside containers (list elements, tuple positions, map values) so local
  inputs such as yecc value stacks settle.
- **CLAU2** Re-infer only the components whose inputs, read callee summaries or read fun facts
  changed since the previous pass; report skipped components per pass.

**Acceptance Scenarios**:

1. **Given** the `parsers.erl` fixture, **When** it is compiled with type output, **Then** its
   local inputs settle before the final pass and its types move toward the recorded expectations.
2. **Given** a fixture whose inputs settle early, **When** later passes run, **Then** the stage-time
   output shows those components skipped and all inference tests pass unchanged.

---

### User Story 2 - Validated on every supported platform (Priority: P1)

A maintainer can state, with recorded evidence, that Clause passes its gates on Windows x86-64,
Linux x86-64/ARM and macOS Apple Silicon, and that known crashes are fixed.

**Why this priority**: the project promises these platforms; unvalidated hosts are gaps.

**Independent Test**: run the full gate plus fixture goldens on each host and record the result.

**Open subtasks**:

- **VAL1** Validate macOS Apple Silicon (full gate plus fixture goldens).
- **VAL2** Broaden OTP compatibility evidence: opt-in upstream Common Test suites against a matching
  OTP; differential goldens for every enabled feature, exclusions published.
- **VAL3** Close the test migration ledger: every adapter or synthetic success test replaced by
  executable coverage or kept with a recorded reason.
- **VAL4** Validate native Linux AArch64 (and armhf if available), including the missing-program
  spawn case qemu cannot show.
- **VAL5** Timer stress run passes under the thread sanitizer on Linux without suppressions.
- **VAL6** Find and fix the compiler crash on cold builds with several jobs; 20 cold optimized
  builds with 4 jobs pass.

**Acceptance Scenarios**:

1. **Given** a native host of each platform, **When** the full gate runs, **Then** every test passes
   or a gap is recorded with its reason.
2. **Given** 20 cold optimized builds with 4 jobs of the mnesia program, **When** they run, **Then**
   none crashes.

---

### User Story 3 - Remaining language and runtime features (Priority: P2)

An Erlang developer's program that uses nested exception handling, source locations in stack
traces, an options file, generational collection or several runtimes in one host behaves as on
OTP, or the difference is documented.

**Why this priority**: these are the last observable gaps against OTP in common code.

**Independent Test**: each subtask has its own golden compared with OTP output.

**Open subtasks**:

- **CLAU9** Nested `try`/`catch`/`after` across local, remote, builtin and fun calls run every
  cleanup once in OTP's order with OTP's exception and stack (golden `nested_exceptions`).
- **CLAU10** Inference: a `case` on a value derived from an argument splits the function's type;
  optional report of calls no callee type admits.
- **CLAU11** Source files and lines in stack traces, `error_info` from `error/3` and failing
  builtins, crash reports formatted as OTP's; the related `differences.md` rows removed.
- **RT6** `--args-file` options file. *Likely already delivered by plan 30 DIST4a2/DIST4a3a (the
  "not implemented" message no longer exists): verify against the success criteria and close.*
- **RT7** (optional) Generational garbage collection: measure whether an old heap pays off; adopt
  OTP's `fullsweep_after`/`minor_gcs` semantics or record the rejection.
- **RT8** (optional) Decide whether several runtimes in one host exchange terms (atoms by spelling,
  foreign pids/ports/references) or keep today's `wrong_owner` refusal as the contract.

**Acceptance Scenarios**:

1. **Given** the `nested_exceptions` golden, **When** run under Clause, **Then** output matches OTP.
2. **Given** a crashing process, **When** its crash report prints, **Then** frames carry file and
   line as OTP's do.

---

### User Story 4 - Scope decisions recorded (Priority: P2)

A maintainer finds, for each optional capability, a published decision (selected with its own
plan, deferred, or omitted) and the boundary behavior users meet.

**Why this priority**: undecided scope blocks the final boundary (User Story 6).

**Independent Test**: each decision has a contract section in `docs/` and, where stated, a golden
of the boundary behavior.

**Open subtasks** (all **Decision** steps):

- **RT1** Dynamic modules and code upgrades: static-only, native dynamic libraries, or an upgrade
  model; static-only failures of `code:load_*` documented.
- **RT2** Atom collection: bounded permanent atoms, or collection roots and policy.
- **CLAU3** Behavior-changing attributes (`compile` options, `nifs`, `{d, ...}`,
  `warnings_as_errors`, others): per-attribute decision; rejected ones keep diagnostics.
- **CLAU4** Public stage interchange: a concrete consumer named or deferral recorded.
- **CLAU5** Intermediate-stage reader reservations confirmed (depends on CLAU4).
- **RT3** C/FFI interoperability: an external caller and minimal API named, or deferral.
- **RT9** Numeric scope beyond finite binary64 floats and arbitrary integers.
- **CLAU6** Project schema extensions (profiles, dependencies, exclusions, packages, watch, parallel
  builds): demand recorded per item.

---

### User Story 5 - Parse transforms closed and documented (Priority: P2)

A user with a project that uses parse transforms (lager- or qlc-style) follows the documentation
and compiles it.

**Independent Test**: execute every documented command with host OTP; full gate once with and once
without host OTP.

**Open subtasks**:

- **CLAU7** Real projects with transforms compile past the transform stage (recorded, not a gate);
  user documentation (requirements, invocation, code paths for precompiled transforms, when to
  precompile, lookup order, diagnostics and remedies) with every example executed; `--help` names
  the options; contract docs updated.

---

### User Story 6 - Final release boundary (Priority: P3)

A new user reads the README, builds and runs a multi-process Erlang program as an executable, and
the docs say exactly what is implemented, validated, deferred or omitted.

**Why this priority**: the closing step; depends on all others.

**Open subtasks** (in order):

- **RT4** Reset every versioned ABI name (service symbols, namespaces, descriptor revisions) to v1.
- **RT5** Rename runtime builtin sources to `builtin_<name>` (depends on RT4).
- **CLAU8** Publish the final implementation and validation boundary; README commands executed as
  written; fresh full gate on every available host.

### Edge Cases

- A subtask whose work turns out to be already delivered by another plan (RT6) is verified and
  closed with evidence, not reimplemented.
- An optional subtask that is not selected is recorded as deferred or omitted, never checked as
  implemented.
- A host that is unavailable (native ARM, macOS) is recorded as a gap, never as a pass.
- A step that grows beyond one reviewable change is split into lettered sub-steps before coding.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The meta-feature MUST list every open plan 11 step exactly once, with its original
  step code, dependencies and success criteria (detail kept in the source plan).
- **FR-002**: Each subtask MUST end in one focused commit titled `[plan11] <code>. <title>` and a
  1-2 line record in `11-finished.md`.
- **FR-003**: A subtask MUST be checked only with recorded evidence (test results, measurements,
  published decision).
- **FR-004**: Decision subtasks MUST publish a contract in `docs/` and enable no feature by
  themselves.
- **FR-005**: Every observable difference from OTP found or introduced MUST be recorded in
  `docs/differences.md` (constitution Principle II).
- **FR-006**: Ordering constraints MUST hold: CLAU1 before CLAU2; CLAU5 after CLAU4; RT5 after RT4;
  CLAU8 last, after VAL1–VAL5, CLAU9–CLAU11, RT6–RT9, RT4, RT5 and selected optional work.

### Key Entities

- **Subtask**: an open plan step: code, title, dependencies, success criteria, tests, state.
- **Workstream**: a user story grouping subtasks by outcome.
- **Evidence record**: the gate run, measurement or decision document that closes a subtask.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: All 26 open plan 11 subtasks are closed as implemented, decided, deferred or omitted,
  each with its evidence record.
- **SC-002**: The luerl project build spends measurably less inference time than the 58W baseline,
  and `parsers.erl` settles its local inputs.
- **SC-003**: The full gate passes on Windows x86-64, Linux x86-64, native Linux AArch64 and macOS
  Apple Silicon, or each missing host is a recorded gap.
- **SC-004**: 20 of 20 cold optimized multi-job builds of the mnesia program complete without a
  crash.
- **SC-005**: A first-time user builds and runs the README's multi-process example by following it
  as written.

## Assumptions

- The source plan file stays the home of detailed evidence and history; this spec is the working
  list. Removing or replacing the source plan is a separate decision.
- The constitution's gates (quality gate first, fast gate per step, full gate at phase completion)
  apply to every subtask.
- Optional items (CLAU3–CLAU6, RT1–RT3, RT7–RT9) may end in deferral; that still closes them.
- macOS and native ARM hosts are needed for VAL1 and VAL4; until available they stay open.
