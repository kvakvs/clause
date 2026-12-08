<!--
Sync Impact Report
- Version change: template (unversioned) → 1.0.0
- Principles (all new, imported from AGENTS.md plus the amendment request):
  - I. Clean-Room Rewrite, No OTP Licensed Code
  - II. Maximum Compatibility with Documented Erlang/OTP
  - III. Performance by Design
  - IV. Black-Box and End-to-End Verification
  - V. Readable, Low-Complexity Code
- Added sections: Engineering Standards, Development Workflow and Quality Gates, Governance
- Removed sections: none (template placeholders replaced)
- Moved out of AGENTS.md: "Differences from Erlang/OTP", "Code Style Guide", the principle-level
  bullets of "When Coding" and "Testing Strategy"; AGENTS.md now points here.
- Templates: .specify/templates/* read this file at runtime; not modified by this amendment.
- Deferred TODOs: none
-->

# Clause Constitution

Clause compiles pure Erlang (OTP 29) through LLVM into native executables that keep Erlang's
process model: isolated memory, preemptive task switching, message passing and garbage collection.

## Core Principles

### I. Clean-Room Rewrite, No OTP Licensed Code

Clause is a new implementation written from scratch, not a port of BEAM, ERTS or OTP libraries.

- OTP source, and any file copied from it, MUST remain transient (`references/otp`, gitignored) and
  MUST NOT join the Clause repository.
- The OTP checkout MAY be read to learn documented behavior, test expectations and edge cases;
  Clause code MUST be written anew, not translated line by line from OTP sources.
- Observations, oracle data and golden-master outputs MAY be committed; license-protected files
  MUST NOT.
- Golden-master fixtures MUST be owned by the project, generated once from Erlang/OTP; building and
  testing Clause MUST NOT require an Erlang/OTP installation.

Rationale: a clean code base keeps Clause free of license entanglement and free to choose its own
architecture.

### II. Maximum Compatibility with Documented Erlang/OTP

The documented Erlang/OTP language and API is the contract; existing pure Erlang projects MUST build
and run with as few changes as possible.

- Observable behavior MUST match OTP wherever feasible: results, ordering, error terms, stack
  traces, limits, diagnostics, printing and edge-case semantics.
- Every known observable difference MUST be recorded in `docs/differences.md` with OTP's behavior,
  Clause's behavior and the owning contract document; the row MUST be removed or updated when the
  difference is fixed.
- Features that are not implemented yet belong in the plans and `docs/features.md`, not in
  `docs/differences.md`.
- Dynamic code loading and hot upgrade MAY be provided as separate SO/DLL modules or dropped.
- The reference is the latest `maint-29` branch, pinned per `docs/otp-reference.md`; the pin MUST
  NOT change silently.

Rationale: users adopt Clause to run their existing Erlang code; every deviation is a porting cost.

### III. Performance by Design

Clause exists to produce fast native code; performance is a design input, not an afterthought.

- Generated code, the runtime and libraries MUST be designed for speed and low memory traffic; hot
  paths SHOULD be implemented as C++ builtins where that is viable.
- Optimizations MUST NOT change observable Erlang/OTP semantics (Principle II).
- Performance claims MUST be backed by measurements on real workloads and benchmarks, compared with
  OTP and with the previous Clause baseline; the goal is to match or beat OTP on every kernel.
- The compiler itself MUST stay fast enough for large real projects.

Rationale: native compilation is only worth its cost if it is measurably faster than the BEAM.

### IV. Black-Box and End-to-End Verification

Behavior is proven by running real Erlang code through real compiler stages and the real runtime.

- Tests MUST prefer real Erlang sources and project fixtures exercised through the `clau` CLI,
  checking exit status, diagnostics, generated artifacts and executable behavior.
- Mocks and assertions on private implementation details MUST NOT be used where a real workflow can
  cover the behavior; observable behavior SHOULD be compared with Erlang/OTP golden masters.
- Focused unit tests are allowed only for important edge cases or invariants that black-box tests
  cannot cover reliably; coverage MUST NOT be duplicated across layers.
- A condition that neither valid Erlang source nor a linked consumer can reach MUST be an `assert` in
  product code, not a test.
- A passing test program MUST print `<program name>: ok`; a program expected to fail MUST NOT print
  it.
- Code that does nothing (stubs, placeholders, "not supported" paths) MUST NOT be tested.

Rationale: end-to-end evidence is what proves compatibility; unit tests of internals mostly freeze
implementation choices.

### V. Readable, Low-Complexity Code

Code is written for human readers and kept simple enough to change safely.

- New functions and files MUST keep cyclomatic complexity low, as enforced by Lizard and clang-tidy.
- Quality findings MUST be fixed, not silenced by raised thresholds or suppressions.
- Class fields and functions MUST document their intent in 1–2 line comments; new feature code
  SHOULD carry a short tag naming the feature that introduced it (not for trivial one-line changes).
- All C++ MUST be clang-formatted; all `.erl` and terms files MUST be erlfmt-formatted, except files
  with intentionally planted syntax errors.

Rationale: a compiler and runtime of this size stay maintainable only if each piece is small and
explained.

## Engineering Standards

- Language and build: C++23 for the preprocessor, parser, compiler (`clau`) and the separately
  built runtime (`clause_runtime`), in one repository; CMake; all targets treat warnings as errors.
- Targets: Windows x86, Linux x86 and ARM, macOS on Apple Silicon.
- APIs stay project-internal C++23; C-compatible headers and external interop are deferred until
  there is a concrete need. Compiler stages exchange internal owned data; public interchange formats
  are deferred.
- Naming: internal class/struct fields use a trailing underscore (rename existing fields when
  touching them); constants and `inline constexpr` constants use `ALL_CAPS_SNAKE_CASE`; functions
  and local variables use `lower_snake_case`; public classes and structs use `CapitalCase`, private
  ones MAY use `lower_snake_case`.

## Development Workflow and Quality Gates

- Before a clean commit, `check-quality` (Lizard and clang-tidy) MUST pass in a freshly configured
  build with compiler and runtime enabled, and all code MUST be formatted.
- Tests run in tiers: the fast gate per step, area golden cases for library work, the full gate at
  phase completion. Operational details (tiers, CPU budget, toolchain, scope of rechecks) live in
  `AGENTS.md` and `docs/validation.md`.

## Governance

- This constitution supersedes other practice documents. `AGENTS.md` holds operational guidance for
  agents (toolchain, resources, plans, test logistics) and MUST NOT contradict it.
- Amendments are made with `/speckit-constitution`, recorded with a version bump and a Sync Impact
  Report, and principles removed from here MUST NOT linger in `AGENTS.md`.
- Versioning: MAJOR for removing or redefining a principle, MINOR for a new principle or materially
  expanded guidance, PATCH for clarifications.
- Every plan, spec and review MUST check compliance with these principles; any deviation MUST be
  justified in the plan, and any resulting OTP difference recorded per Principle II.

**Version**: 1.0.0 | **Ratified**: 2026-12-08 | **Last Amended**: 2026-12-08
