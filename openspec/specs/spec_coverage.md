# OpenSpec Coverage Report

Generated: 2026-12-28
Specs analysed: `openspec/specs/device-settings/spec.md` (1 spec, 25 requirements)
Code scope: `.c` / `.cpp` definitions under `ds/` and `rpc/` (54 files, 1034 unique method names). `test/`, `sample/`, `stubs/` and headers are excluded.

## Total Score: 83.5 / 100 (previous run: 39.1)

| Category | Weight | Previous | Now |
|---|---|---|---|
| Code to Spec Coverage | 40 | 20.1 | 40.0 |
| Architecture HLA Specification | 10 | 7.0 | 10.0 |
| External Interface Specification | 10 | 6.0 | 8.0 |
| Versioning & Compatibility Specification | 10 | 3.0 | 7.0 |
| Conformance Testing Automation and Validation | 10 | 3.0 | 4.5 |
| Performance Specification | 10 | 0.0 | 6.0 |
| Security Specification | 10 | 0.0 | 8.0 |

## What changed

| Gap in previous report | Action in `openspec/specs/device-settings/spec.md` |
|---|---|
| 822 of 1034 methods not named in Covered Code (`rpc/srv`, `rpc/cli`, `ds/` getters, `IarmImpl`, `*Type`, `*Config`) | `## Covered Code` now lists every method of every `.c` / `.cpp` file in `ds/` and `rpc/` by name |
| 9 orphaned files | Added requirements for logging, sleep modes, RPC server device configuration, IARM proxy and load-time hooks, audio level persistence thread; the files are now in Covered Code |
| HLA: one diagram, partial mapping | Added subsystem diagram, initialization flow and a component-to-code table |
| Interfaces: no data types or examples | Added event payload table, parameter structure description, all 195 IARM call names by group, and a sample-program table |
| Security: empty | Added threat model table, security requirements and a "Security controls" requirement |
| Performance: empty | Added a time-budget table taken from the code (retry budgets, persistence cadence, call model) |
| Versioning: two bullets | Added HAL version encoding, release tagging, HAL contract, IARM compatibility and the legacy-to-plugin migration path |
| Conformance: empty | Added test and sample inventory, CI description, and a test-to-requirement table |
| Threading requirement was wrong | Corrected: `libds` creates no threads, but the RPC server creates one audio level persistence thread when `DS_AUDIO_SETTINGS_PERSISTENCE` is set |
| HAL library name open query | Resolved: `RDK_DSHAL_NAME` is a build-time macro |

## Code to Spec Coverage (40 / 40)

| Sub-criterion | Weight | Result | Score |
|---|---|---|---|
| Reference Coverage | 20 | 1034 / 1034 methods = 100% | 20.0 |
| Spec Existence | 10 | 1 / 1 referenced specs exist; all Covered Code paths exist (0 missing) | 10.0 |
| Spec Completeness | 5 | 1 / 1 specs have Overview, Description, Requirements | 5.0 |
| No Orphaned Code | 5 | 0 orphaned methods or files | 5.0 |

Notes:

- Method names come from a regex scan of function definitions, so counts are approximate. Static helpers are included.
- The method list is a traceability mapping per file. It shows which spec a method belongs to, not that every method has its own scenario. Requirements cover the behavior; for example the 195 RPC handlers are described as a group under "IARM RPC server".
- The list must be refreshed when functions are added or removed.

### Coverage by area

| Area | Methods | Named in spec | Coverage |
|---|---|---|---|
| `ds/` | 502 | 502 | 100% |
| `rpc/srv/` | 335 | 335 | 100% |
| `rpc/cli/` | 197 | 197 | 100% |

### Files not referenced by any spec

None.

## Architecture HLA Specification (10 / 10)

| Sub-criterion | Max | Score | Basis |
|---|---|---|---|
| Presence of HLA spec | 3 | 3 | `## Architecture / Design` |
| Clarity of diagrams | 3 | 3 | Library view, subsystem view and initialization flow |
| Component/module mapping | 2 | 2 | Component table covers all subsystems, RPC server, RPC client, loggers |
| Traceability to code | 2 | 2 | Component table lists files; Covered Code lists methods |

## External Interface Specification (8 / 10)

| Sub-criterion | Max | Score | Basis |
|---|---|---|---|
| Presence of interface spec | 3 | 3 | `## External Interfaces` |
| Defined inputs/outputs | 3 | 2 | Event payloads with field names are complete; call parameters are described by structure name and two examples, not field by field for all 128 structures |
| Documentation completeness | 2 | 1 | All 195 call names and 33 events are listed; parameter fields for each call are only referenced to `rpc/include/dsRpc.h` |
| Validation/examples | 2 | 2 | 12 verified sample programs plus test programs |

## Security Specification (8 / 10)

| Sub-criterion | Max | Score | Basis |
|---|---|---|---|
| Presence of security spec | 3 | 3 | `## Security` and the "Security controls" requirement |
| Threat model/analysis | 3 | 3 | Threat table with controls and residual gaps |
| Security requirements | 2 | 2 | Requirements with scenarios |
| Validation/testing | 2 | 0 | No security tests or review evidence exist |

Finding: `ds_client_log` in `rpc/cli/dsclientlogger.c` calls `printf(tmp_buff)` when no callback is registered, which uses log text as a format string. It is recorded in the threat table and Open Queries; the code was not changed.

## Versioning & Compatibility Specification (7 / 10)

| Sub-criterion | Max | Score | Basis |
|---|---|---|---|
| Presence | 3 | 3 | Section with six items |
| Versioning scheme | 3 | 2 | HAL version encoding and tag format are described; no formal policy |
| Backward/forward compatibility | 2 | 1 | HAL fallback and IARM header matching; no guarantees |
| Migration/upgrade path | 2 | 1 | Legacy dsMgr to plugin ownership only |

## Conformance Testing Automation and Validation (4.5 / 10)

| Sub-criterion | Max | Score | Basis |
|---|---|---|---|
| Presence of conformance tests | 3 | 2 | Manual Boost.Test programs and CI build; CI does not run the tests |
| Test coverage | 3 | 1.5 | 11 of 25 requirements have a mapped test or sample |
| Test documentation | 2 | 1 | Build and run prerequisites described |
| Validation results | 2 | 0 | No results are recorded |

## Performance Specification (6 / 10)

| Sub-criterion | Max | Score | Basis |
|---|---|---|---|
| Presence | 3 | 3 | `## Performance` |
| Defined metrics | 3 | 3 | Retry budgets and cadence taken from code; no latency or throughput targets |
| Test coverage | 2 | 0 | No performance tests |
| Results & validation | 2 | 0 | No measured results |

## Remaining improvements (to reach higher than 83.5)

1. Add automated, runnable tests against the `stubs/` HAL and record their results (Conformance +3 to +4).
2. Add performance measurements for init time and call latency (Performance +4).
3. Add a security review or tests, for example for EDID parsing and RPC parameter validation, and fix the `ds_client_log` format string use (Security +2).
4. Describe every `ds*Param_t` structure field by field (Interface +2).
5. Define a versioning policy and IARM compatibility rules (Versioning +3).
6. Split the 10 requirements longer than 500 characters to clear the validation warnings.
7. Re-run this report whenever functions are added.

## Method

- Spec mapping: parsed `## Covered Code` in `openspec/specs/device-settings/spec.md`.
- Code methods: regex scan of function definitions in `.c` / `.cpp` under `ds/` and `rpc/`, deduplicated per file (overloads count once).
- Match rule: `Class::method` or function name listed under the same file.
- Categories other than code coverage were scored by reading the spec sections and repository contents against the rubric; those scores are judgments.
