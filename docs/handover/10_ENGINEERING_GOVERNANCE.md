# 10 --- Engineering Governance

## 1. Source control

Suggested branches: - `main` - `develop` if the team needs an
integration branch - `feature/*` - `fix/*` - `research/*` - `release/*`

`main` must remain buildable. Use short-lived branches and pull
requests.

## 2. Code standards

-   C++ Core Guidelines as baseline.
-   RAII for resource ownership.
-   Explicit lifetime and ownership.
-   Avoid unexplained raw owning pointers.
-   No hidden cross-module dependencies.
-   No uncontrolled global mutable state.
-   No hardcoded asset paths.
-   Strict warnings.
-   clang-format and clang-tidy.
-   Public interfaces must be documented.
-   Error paths must be tested.

## 3. Code review checklist

Reviewers verify: - Module boundary respected. - Threading assumptions
documented. - Resource lifetime safe. - Error handling present. - Tests
included. - Performance implications considered. - Platform
compatibility addressed. - Dependencies justified. - Documentation
updated. - ADR updated where required.

## 4. Definition of Done

A feature is done when: - Implementation is committed. - Relevant tests
pass. - Browser/native compatibility is validated where relevant. -
Memory ownership is documented. - Performance impact is measured. -
Public interfaces are documented. - Diagnostics are usable. - No
unresolved critical defects remain.

## 5. Documentation structure

Every subsystem should contain: - README - Architecture overview -
Public API - Data ownership - Threading contract - Dependencies -
Failure behaviour - Test plan - ADR references

## 6. Change control

Any change to a baseline architecture decision requires: 1. Problem
statement 2. Options considered 3. Impact assessment 4. Updated or new
ADR 5. Review by architecture owner 6. Migration plan where required

## 7. Ownership model

Assign named owners before implementation: - Engine architecture owner -
Build/toolchain owner - Rendering owner - Physics/animation owner -
World/streaming owner - Browser platform owner - QA/performance owner

One person may own multiple areas in a small POC team, but ownership
must be explicit.
