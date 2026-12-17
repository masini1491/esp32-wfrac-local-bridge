# Unfinished work queue

> **Current Hot coordination only.** Completed work is preserved in Git/PR history rather than retained as executable Hot tasks.

## P2-R-CI2 — Reusable Monotonic Deadline Budget

**HOT / ADMITTED — queue only; launch NOT AUTHORIZED / NOT RUN.** User authorized sole-Hot admission on 2026-12-17. Planning baseline `df422ef93286ffda35b6645fcd6f1e88b2de7414`; CI1 closed / accepted for offline receipt format only (PR #35, merge `c301bca464aace980b17ed368ff4d6fca8ecc548`, Host 49996542298 PASS; SDK runtime NOT_RUN, Windows revalidation BLOCKED). ChatGPT owns independent acceptance; Codex candidate implementation requires separate launch approval.

- Goal: extract the existing D1 Budget into a reusable SDK-free C++17 test-side candidate, not a second transport model. Preserve existing D1/D2-P0/D2-P1 predicates and all 76 existing cases (36/26/14). See [P2-R decision](evidence/inbox/gatea-d2-p2r-transport-architecture-replan-20261217.md).
- Exact candidate paths only: `tests/host_cpp/deadline_budget.hpp`, `tests/host_cpp/test_deadline_budget.cpp`, `tests/host_cpp/test_deadline_d1.cpp`, `tests/host_cpp/run_deadline_d1.py`. Reuse shared implementation in existing tests; register direct tests and input hashes in existing runner. No production components/public API, workflow or selector changes.
- Acceptance: one shared monotonic operation budget, remaining time before/after controllable operations, sticky expiry/fault, negative/regressing clock and arithmetic overflow fail closed, safe signed timeout conversion including zero/infinite-wait ambiguity; direct boundary tests and all existing regressions preserved. No claim of actual SDK cancellation, hard synchronous return, TLS or quiescence.
- Validation after separate launch: ordinary Linux Host CI only, confirm actual selector dns=false/callback=false/compile=false before push; STOP on unexpected route, scope expansion or missing prerequisite. Deliver isolated Draft PR, exact head, changed paths, test counts, CI IDs and diff check; independent ChatGPT review before merge or closure. No manual dispatch, Windows diagnostics, SDK build/runtime or real network/hardware.


**All other work remains parked/Cold.** P2-B2-P0 closed; P0 1/1 consumed; B2c COLD / NOT_ADMITTED, trusted entry and effective cgroup delegation UNKNOWN, independent campaign control NOT_ESTABLISHED. P2-R-W1 COLD / NOT_ADMITTED / NOT RUN. Stage 3 PARKED/BLOCKED; WSL A3 0/1; P2-A/B1 1/1 consumed; Gate A PENDING/UNPROVEN; Gate B HOLD; hardware pending; library PRESERVED. I-B 90/120 s reserved, actual UNKNOWN, 30 s frozen. No Draft 4, vswhere, local environment diagnostics, privileged execution, guard/negative-control launch, SDK ELF, real network/hardware or manual diagnostic dispatch. No adjacent increment admitted.
