# Unfinished work queue

> **Current Hot coordination only.** Completed work is preserved in Git/PR history rather than retained as executable Hot tasks.

## P2-R-CI5 — Reusable Attempt Coordinator

**HOT / ADMITTED — queue only; launch NOT AUTHORIZED / NOT_RUN.** User authorized sole-Hot admission. Planning baseline `c6bb4ac211ac99806855647b8ab557d0ef5fbdce`.

- Goal: incremental offline integration of CI2 DeadlineBudget, CI3 TerminalResult and CI4 OwnerLifecycle behind a reusable test-only C++17 coordinator. Not an observed SDK defect or production adapter implementation.
- Exact candidate paths: `tests/host_cpp/attempt_coordinator.hpp`, `tests/host_cpp/test_attempt_coordinator.cpp`, `tests/host_cpp/test_deadline_d1.cpp`, `tests/host_cpp/run_deadline_d1.py`. D1 Attempt must actually delegate cross-model decisions to coordinator; preserve fixture clock, parser, simulated I/O, counters and resource effects. Keep existing three model headers and D2 unchanged; no SDK types, real handles, production changes, workflow or selector edits.
- Ten independent cases: A1 normal completion/cleanup/publication order; A2 expired deadline rejects new I/O; A3 clock fault fails closed; A4 terminal decision cannot be overwritten; A5 no success publication before acknowledged cleanup; A6 in-flight blocks release and next attempt; A7 drained in-flight permits later cleanup without rewriting finalized result; A8 failed/unknown close stays quarantined; A9 overflow primary error preserved and failed cleanup cannot update actual SchemeCache; A10 completion deadline separate from cleanup elapsed time. Preserve existing D1 predicates, CI3 overflow negative handoff, CI4 close admission and fixed D2 inventories. No duplicate fixture-side decision logic or bypass of shared gates.
- Runner: independent strict C++17 executable and input hashes; expected 116/116 = 10 coordinator + 10 owner + 11 terminal + 8 budget + 37 D1 + 26 D2-P0 + 14 D2-P1. Preserve pinned parser acquisition and existing commands.
- After separate launch approval: ordinary Linux Host CI only; actual staged selector dns=false/callback=false/compile=false before push; STOP on scope drift, unexpected routing or missing prerequisites. Isolated Draft PR, exact head/base/test merge/tree, actual counts and CI IDs, diff check; independent ChatGPT acceptance before merge/closure. No manual dispatch, Windows diagnostics, SDK build/runtime or real network/hardware. No claim of actual SDK cancellation, callback lifetime, physical quiescence, hard return or production resource safety.

### CI4 closure evidence

P2-R-CI4 closed / accepted for offline reusable ownership state model only (PR #38, candidate `0bb02fce8220d9f1465a98163eadeb7e1b8524c1`, merge `bb1f74a1d7b0e2fed05c50263d3c515ba2ef0020`, reviewed tree `553ddb18490f24edf6cf1634df97099b581e1cc6`, main Host CI 50075318019 / job 154381319476 PASS 25/25 steps and 106/106 cases). Candidate Host CI 50074629971 / job 154378903675 PASS 106/106; SDK Scope CI 50074630020 all false, SDK suites SKIPPED / NOT_RUN. Actual SDK cancellation, callback lifetime, hard synchronous return, TLS and physical quiescence remain UNPROVEN. No next task admitted.

### Prior closure evidence

 P2-R-CI3 closed / accepted for offline reusable terminal result and synthetic D1 SchemePolicy handoff only (PR #37, candidate `16753aa15f7da4c2706c1042ff6b43d5171ade7a`, merge `e83e3f4718990b53c042d81930d4ae81521f1b79`, reviewed tree `360acd25c16708085d36d315f63d2d9beb4b3dfb`, main Host CI 50070828103 / job 154365581787 PASS 25/25 steps and 96/96 cases). Candidate Host CI 50069935205 / job 154362505790 PASS 96/96; SDK Scope CI 50069935103 all false, SDK suites SKIPPED / NOT_RUN. Actual SDK cancellation, hard synchronous return, TLS and physical quiescence remain UNPROVEN. CI2 closure evidence retained in prior Git history. CI3 closure Host CI 50071182668 PASS.

**All other work remains parked/Cold.** P2-B2-P0 closed; P0 1/1 consumed; B2c COLD / NOT_ADMITTED, trusted entry and effective cgroup delegation UNKNOWN, independent campaign control NOT_ESTABLISHED. P2-R-W1 COLD / NOT_ADMITTED / NOT RUN. Stage 3 PARKED/BLOCKED; WSL A3 0/1; P2-A/B1 1/1 consumed; Gate A PENDING/UNPROVEN; Gate B HOLD; hardware pending; library PRESERVED. I-B 90/120 s reserved, actual UNKNOWN, 30 s frozen. No Draft 4, vswhere, local environment diagnostics, privileged execution, guard/negative-control launch, SDK ELF, real network/hardware or manual diagnostic dispatch. No adjacent increment admitted.
