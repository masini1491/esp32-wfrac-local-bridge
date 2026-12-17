# Unfinished work queue

> **Current Hot coordination only.** Completed work is preserved in Git/PR history rather than retained as executable Hot tasks.

## P2-R-CI0 — Exact offline CI routing prerequisite

**HOT / ADMITTED — Codex selector/test candidate and ordinary Host CI only; NOT RUN.** User authorized CI0 as the sole active increment; CI1 paused. Base `b798f5536fa5b0c3f60be023f547ae84595fffbe`. Codex observed CI1 proposed paths select dns/callback/compile=true; ChatGPT confirmed unknown-path fallback in tools/ci_scope.py. No CI1 candidate or SDK execution occurred.

- Scope: tools/ci_scope.py and tests/ci_scope/test_ci_scope.py only. Establish the minimum exact CI1 receipt-format candidate file paths, including any needed offline test registration path, and document their list in the candidate report. No directory-wide fixture exemption. If safe exact routing cannot be established within these two files, STOP.
- Preserve unknown-path fail-closed behavior, rename-source handling, mixed-path union, protected workflow checks, full-matrix authorization and all unrelated routes. Exact-path exemption is not a general SDK validation waiver; CI1 must independently verify its actual diff is receipt-format-only and within the reviewed list. SDK-relevant changes outside the exact list retain existing conservative routing.
- Offline regression: CI0 own diff and exact CI1 path set select all three false; nearby unknown paths select all true; mixed known SDK paths select the appropriate suites; rename sources and unknown mixed paths retain conservative behavior. Confirm actual PR routing before push using the candidate selector and actual changed paths; STOP if any SDK suite would run. Existing Host CI only, no workflow changes, manual dispatch, SDK execution or environment diagnostics.
- Deliver isolated Draft PR, exact head, changed paths, regression counts, CI job/run IDs, actual SDK jobs skipped/NOT_RUN, diff check, and proposed exact CI1 path list. ChatGPT independent acceptance before merge or CI1 reactivation. No adjacent implementation.

## Paused predecessor — P2-R-CI1 (NOT_ADMITTED for execution)

Original contract preserved verbatim at [TASKS.md@b798f553](https://github.com/masini1491/esp32-wfrac-local-bridge/blob/b798f5536fa5b0c3f60be023f547ae84595fffbe/TASKS.md). Resume only after CI0 acceptance and explicit reactivation. CI1 implementation, tests, PR and CI remain NOT_RUN.

**All other work remains parked/Cold.** P2-B2-P0 closed; P0 1/1 consumed; B2c COLD / NOT_ADMITTED, trusted entry and effective cgroup delegation UNKNOWN, independent campaign control NOT_ESTABLISHED. P2-R-W1 COLD / NOT_ADMITTED / NOT RUN. Stage 3 PARKED/BLOCKED; WSL A3 0/1; P2-A/B1 1/1 consumed; Gate A PENDING/UNPROVEN; Gate B HOLD; hardware pending; library PRESERVED. I-B 90/120 s reserved, actual UNKNOWN, 30 s frozen. No Draft 4, vswhere, local environment diagnostics, privileged execution, guard/negative-control launch, SDK ELF, real network/hardware or manual diagnostic dispatch. No adjacent increment admitted.
