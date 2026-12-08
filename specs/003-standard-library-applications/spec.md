# Feature Specification: Standard Library and Applications (meta-feature, from plan 21)

**Feature Branch**: `003-standard-library-applications`

**Created**: 2026-12-08

**Status**: Draft

**Input**: User description: "Import unfinished todo list steps from .agents/21-lib.md and convert it
into a separate meta-feature which will then contain open subtasks to work on"

**Source plan**: [.agents/21-lib.md](../../.agents/21-lib.md) (working rules, C++/Erlang choice,
appendix of documented APIs stay there; finished work in
[21-finished.md](../../.agents/21-finished.md), declined in [00-reject.md](../../.agents/00-reject.md)).

## Overview

Clause ships its own implementations of OTP's documented modules so programs need no OTP sources.
Every documented module of `erts`, `kernel`, `stdlib`, `crypto`, `public_key` and `ssl` is done, as
are most of what MongooseIM needs. This meta-feature holds what is left: optional `ssl` features,
test-support applications, and NIF dependencies. Subtask codes are kept for commits
(`[plan21] <code>. <title>`).

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Test suites run under Clause (Priority: P1)

A developer compiles a project's EUnit tests and Common Test suites with Clause and runs them,
getting the same results and output as on OTP.

**Why this priority**: emqx alone has 140 test files using EUnit and 306 using Common Test; without
them projects can build but not verify themselves.

**Independent Test**: goldens generated once from OTP: an EUnit module with generators and fixtures,
and a small Common Test suite with groups, config and hooks.

**Open subtasks**:

- **LIB82** `eunit`: `test/1,2`, `start/0`, `stop/0`; the `eunit.hrl` macros and its parse
  transforms (depends on parse transforms); generators, fixtures, timeouts, parallel groups, the
  server, the text listener and surefire reports; output as OTP's.
- **LIB83** `common_test`: `ct` (70 functions suites call: `pal`, `fail`, `sleep`, `timetrap`,
  `get_config`, ...), a `ct_run`-like runner (suites, groups, `init_per_*`/`end_per_*`, config,
  `priv_dir`/`data_dir`, hooks, logs), `ct_testspec`, `ct_doctest`, `ct_property_test`; modules
  needing distribution or other applications declined as OTP behaves without them.

**Acceptance Scenarios**:

1. **Given** an EUnit test module, **When** compiled and run through `eunit:test/1`, **Then** pass
   and fail counts and output match OTP.
2. **Given** a Common Test suite, **When** run by the runner, **Then** case results, comments and
   logs directories match OTP's shape.

---

### User Story 2 - MongooseIM builds without NIF failures (Priority: P2)

A user builds MongooseIM with its dependencies, and modules that load C NIFs either use Clause-owned
replacements or load the NIFs through the runtime.

**Why this priority**: the last blocker of the MongooseIM build; deliberately scheduled last.

**Independent Test**: the MongooseIM project reaches code generation and linking; a golden for each
replaced NIF module.

**Open subtasks**:

- **MIM8** Investigate NIF loading through the runtime; or Clause-owned C++ replacements for the
  popular NIF modules (`exml_nif`, `jiffy`, `fast_pbkdf2`, `stringprep`); `-nifs` stays rejected
  until then.

---

### User Story 3 - Optional `ssl` features on request (Priority: P3)

A user needing protocol traces, OCSP stapling or legacy TLS/DTLS gets them.

**Open subtasks** (each only on request):

- **LIB81D3c** `log_level` debug traces of records and handshake messages (cannot match OTP's text).
- **LIB81D4b** OCSP stapling: client `stapling` option, staple validation, `missing_ocsp_staple`.
- **LIB81E** TLS 1.0/1.1 and DTLS 1.0/1.2 over `gen_udp`.

---

### User Story 4 - Later extensions beyond OTP's documented functions (Priority: P3)

Optional speed and feature work recorded for later: ETS `select_delete/2`/`select_replace/2` in
portions; C++ speedups for `zip`, `erl_tar`, `file_sorter`, `qlc`; socket options (`{active, N}`,
packet modes, `local` domain, SCTP); an `inet_res` cache; terminfo; real tracing; shell line
editing and job control.

### Edge Cases

- A module enters the library only when all its documented functions work or are declined with a
  reason; a half-done module would shadow OTP's and break programs.
- Representations programs can observe (records, tuples) stay OTP's.
- Functions needing distribution or absent applications return what OTP returns in that situation.
- A faster but incompatible API is added as a separate opt-in, never as a replacement.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: The meta-feature MUST list every open plan 21 step once with its code.
- **FR-002**: Each module MUST implement its OTP 29 documented API with OTP's results, errors and
  printing, written from the documentation without copying OTP sources (constitution Principles I
  and II).
- **FR-003**: Each module family MUST have one golden generated once from OTP.
- **FR-004**: Declined functions MUST be recorded with their reason and behave as OTP does where the
  feature is unavailable.
- **FR-005**: Order MUST be: optional `ssl` steps on request; LIB82, LIB83; MIM8 last.

### Key Entities

- **Library module**: Clause implementation of a documented OTP module, its export list and
  declined functions.
- **Golden**: OTP-generated expected output owned by the project.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: 100% of documented `eunit` and `ct` functions are implemented or declined with a
  reason.
- **SC-002**: The EUnit and Common Test goldens match OTP output.
- **SC-003**: The MongooseIM build gets past semantic analysis with no NIF-related failure.

## Assumptions

- LIB82 depends on parse transform support (plan 11 CLAU7 area) being usable.
- PropEr, `ssh`, `snmp` and `cover` are not provided; modules that need them are declined.
- The appendix of documented APIs in the source plan remains the checklist source.
