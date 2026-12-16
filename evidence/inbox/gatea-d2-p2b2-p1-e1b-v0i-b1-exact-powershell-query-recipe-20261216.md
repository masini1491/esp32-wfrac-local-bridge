# GATEA-D2 / P2-B2-P1 — E1-B V0-I-B1 exact PowerShell query recipe, draft 1

DESIGN ONLY / INDEPENDENT REVIEW PENDING / DO NOT RUN. User authorized V0-R/I-A closure and literal recipe preparation only. Base 68a2be0cc1491653ad83d7646f6ddca044647f5a; Playbook 2e6e493a6cec9dc777413ba7da8af233d8a98f85. No Registry or filesystem read or PowerShell execution performed by ChatGPT. No actual B1/B2/B3 admission, no additional research or diagnostic budget. V0 exact-route freeze INCOMPLETE / BLOCKED.

## 1. Fixed scope and preconditions

[Fixed reviewed I-A/R/B1 design](https://github.com/masini1491/esp32-wfrac-local-bridge/blob/68a2be0cc1491653ad83d7646f6ddca044647f5a/evidence/inbox/gatea-d2-p2b2-p1-e1b-v0r-research-and-v0i-a-reconciliation-20261216.md) L13–26, [closure](gatea-d2-p2b2-p1-e1b-v0r-research-and-v0i-a-reconciliation-20261216.md), V0-I/R proposal 4d23f1c5ca58f313ab5d2f214a8dd7c76eaa92b7. Dot/Gemini full Gmail reviews accept API/field design only; NF-B1-01 requires literal sequence review and separate approval, NF-B1-02 no alternate Registry view/dependency expansion. This document is a review candidate, not executable tooling or admission. No independent parser/runtime validation has been performed; no assertion that the syntax/semantics or host environment is proven. Reviewer must resolve any material issues before approval.

Future user operator only in existing ordinary unelevated trusted Windows PowerShell 7 Core x64 session on intended host; confirm context manually before paste (no privilege/identity probe, no new shell, module installation/import, script file, developer prompt, external executable, dynamic code, command substitution from Registry values or helper process). Existing trusted built-in PowerShell and .NET APIs only; no implicit claim that OS/runtime internals have no side effects. Literal block runs interactively in current process child scope, no saved script. User must confirm fixed approved revision and remaining cumulative budget, and that no untrusted customization intercepts calls. Stop if cannot establish. Existing sufficient user evidence can replace B1; do not run to fill unnecessary fields.

Exact reads: HKLM Registry64 SOFTWARE/Microsoft/Windows NT/CurrentVersion, CurrentBuildNumber and UBR; HKLM Registry32 SOFTWARE/Microsoft/Windows Kits/Installed Roots, KitsRoot10 only. OpenSubKey writable=false; GetValue with DoNotExpandEnvironmentNames, no value/subkey enumeration or alternate view, no VS lookup, no follow/open/hash of returned paths. RegistryKey.GetValue may allocate before type/length check; exact trusted installation/OS values only, no proven pre-allocation cap. Build drift from historical 26200, missing/denied/invalid values, clock/budget failure, unconfirmed context or disposal error => STOP, no retry. No signature/PE or SDK completeness claim. No B2/B3, no Mincore.lib/realtimeapiset.h addition, no V1, no host config or security change.

## 2. Budget, private local data and receipt

One B1 pass only, within remaining original I-B aggregate: at most two base-open attempts, two subkey-open attempts and three GetValue attempts, no retries; dispose each opened key/base even after failure. Zero intentional directory/file/hash reads. 30 s manual operator budget INCLUDING preparation and sanitization; proposed block refuses additional reads at 20 s by Stopwatch or forward wall elapsed, leaving nominal margin only; 30 s full limit is not guaranteed cancellable, sleep/clock/scheduling/blocking may delay cleanup and output. User tracks actual overall elapsed separately; if insufficient remaining time do not paste; if exceeded mark LIMIT_REACHED, no additional reads or rerun, allow cleanup to finish. Block timestamps/elapsed exclude manual preparation and subsequent reporting, not a hard OS bound. No guarantee of complete receipt on interruption/host failure.

Raw KitsRoot10 retained only in a named in-memory global variable WfracB1SdkRootLocal in existing session after all reads/disposal and budget guard succeed; no file write, no display, expansion, evaluation, path use or upload. Refuse existing variable before reads; no overwrite. This explicit transient session-state retention is necessary to allow later local confirmation without re-reading Registry, not authority to inspect the path. If unsuccessful, no intended raw retention; if interrupted or variable creation has ambiguous outcome preserve uncertainty, do not rerun or assume deletion. User keeps original private local evidence and may later confirm the string locally under separately reviewed next scope. Do not send the value, exception text, session transcript, error history, or host identifiers. Closing session/clearing local variable can lose this evidence; no automatic cleanup/recovery read. Built-in history/logging behavior not verified.

Machine receipt is at most seven fixed rows with bounded sanitized values, LF-normalized UTF-8 size count (including conceptual final LF, not terminal rendering). Reserve eighth row and at least 596 bytes for operator-confirmed approved revision, ordinary context, actual full manual elapsed and final disposition. User reports total rows/bytes within 8/4096 including appended row; do not share raw console/error history. All counts are attempts, not success; disposal counts separate. Partial results retain actual statuses; stop reason and cleanup independent. A successful B1 read means observed registry values, not installation validation, exact path authorization, toolchain READY or capability proof. No implicit additional allocation on split; B2/B3 remaining budgets separately reviewed.

## 3. Literal interactive sequence — review only

Future operator may paste the entire block as one interaction only after independent review and separate explicit user approval. Do not split or selectively rerun lines. Prior ordinary context and budget check are manual; block validates PS edition/major and x64 host/process, not elevation. No automatic retry. Exact input and error semantics are to be independently reviewed. No execution or syntax parser run in preparation.

```powershell
& {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $start = [DateTimeOffset]::Now
    $s = @{
        stop = 'NONE'; cleanup = 'OK'; context = 'UNCONFIRMED'
        build = 'NOT_READ'; ubr = 'NOT_READ'; sdk = 'NOT_READ'
        buildValue = '-'; ubrValue = '-'; retained = 'NO'
        baseCalls = 0; keyCalls = 0; valueCalls = 0
        disposeAttempts = 0; disposeOK = 0; field = 'NONE'
    }
    $root = $null

    function Stop-WfracB1([string]$reason) {
        $s.stop = $reason
        throw [System.InvalidOperationException]::new('B1_STOP')
    }

    function Assert-WfracB1Budget {
        $wall = ([DateTimeOffset]::Now - $start).TotalSeconds
        if ($wall -lt 0) { Stop-WfracB1 'CLOCK_ANOMALY' }
        if ($sw.Elapsed.TotalSeconds -ge 20 -or $wall -ge 20) {
            Stop-WfracB1 'LIMIT_REACHED'
        }
    }

    function Close-WfracB1Key($key) {
        if ($null -ne $key) {
            $s.disposeAttempts++
            try {
                $key.Dispose()
                $s.disposeOK++
            } catch {
                $s.cleanup = 'DISPOSE_ERROR'
            }
        }
    }

    try {
        if (-not $IsWindows -or
            $PSVersionTable.PSEdition -cne 'Core' -or
            $PSVersionTable.PSVersion.Major -ne 7 -or
            -not [Environment]::Is64BitOperatingSystem -or
            -not [Environment]::Is64BitProcess -or
            [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne
                [System.Runtime.InteropServices.Architecture]::X64 -or
            [System.Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture -ne
                [System.Runtime.InteropServices.Architecture]::X64) {
            Stop-WfracB1 'CONTEXT_MISMATCH'
        }
        $s.context = 'PS7_CORE_X64'
        if ($null -ne (Microsoft.PowerShell.Utility\Get-Variable -Name 'WfracB1SdkRootLocal' -Scope Global -ErrorAction SilentlyContinue)) {
            Stop-WfracB1 'LOCAL_VARIABLE_ALREADY_EXISTS'
        }

        $h = $null
        $k = $null
        try {
            $s.field = 'build'
            Assert-WfracB1Budget
            $s.baseCalls++
            $h = [Microsoft.Win32.RegistryKey]::OpenBaseKey(
                [Microsoft.Win32.RegistryHive]::LocalMachine,
                [Microsoft.Win32.RegistryView]::Registry64)
            Assert-WfracB1Budget
            $s.keyCalls++
            $k = $h.OpenSubKey('SOFTWARE\Microsoft\Windows NT\CurrentVersion', $false)
            if ($null -eq $k) {
                $s.build = 'NOT_FOUND_IN_APPROVED_SCOPE'
                Stop-WfracB1 'OS_KEY_NOT_FOUND'
            }
            Assert-WfracB1Budget
            $s.valueCalls++
            $v = $k.GetValue('CurrentBuildNumber', $null,
                [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
            if ($null -eq $v) {
                $s.build = 'NOT_FOUND_IN_APPROVED_SCOPE'
                Stop-WfracB1 'BUILD_NOT_FOUND'
            }
            if ($v -isnot [string] -or $v.Length -gt 10 -or
                $v -cnotmatch '\A[0-9]{1,10}\z') {
                $s.build = 'INVALID_TYPE_OR_VALUE'
                Stop-WfracB1 'BUILD_INVALID'
            }
            $s.buildValue = $v
            if ($v -cne '26200') {
                $s.build = 'DRIFT'
                Stop-WfracB1 'BUILD_DRIFT'
            }
            $s.build = 'OBSERVED'
            $s.field = 'ubr'
            Assert-WfracB1Budget
            $s.valueCalls++
            $v = $k.GetValue('UBR', $null,
                [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
            if ($null -eq $v) {
                $s.ubr = 'NOT_FOUND_IN_APPROVED_SCOPE'
                Stop-WfracB1 'UBR_NOT_FOUND'
            }
            if ($v -isnot [int] -or $v -lt 0) {
                $s.ubr = 'INVALID_TYPE_OR_VALUE'
                Stop-WfracB1 'UBR_INVALID'
            }
            $s.ubrValue = $v.ToString([Globalization.CultureInfo]::InvariantCulture)
            $s.ubr = 'OBSERVED'
        } finally {
            try { Close-WfracB1Key $k }
            finally { Close-WfracB1Key $h }
        }
        if ($s.cleanup -ne 'OK') { Stop-WfracB1 'DISPOSE_ERROR' }

        $h = $null
        $k = $null
        try {
            $s.field = 'sdk'
            Assert-WfracB1Budget
            $s.baseCalls++
            $h = [Microsoft.Win32.RegistryKey]::OpenBaseKey(
                [Microsoft.Win32.RegistryHive]::LocalMachine,
                [Microsoft.Win32.RegistryView]::Registry32)
            Assert-WfracB1Budget
            $s.keyCalls++
            $k = $h.OpenSubKey('SOFTWARE\Microsoft\Windows Kits\Installed Roots', $false)
            if ($null -eq $k) {
                $s.sdk = 'NOT_FOUND_IN_APPROVED_SCOPE'
                Stop-WfracB1 'SDK_KEY_NOT_FOUND'
            }
            Assert-WfracB1Budget
            $s.valueCalls++
            $root = $k.GetValue('KitsRoot10', $null,
                [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
            if ($null -eq $root) {
                $s.sdk = 'NOT_FOUND_IN_APPROVED_SCOPE'
                Stop-WfracB1 'SDK_VALUE_NOT_FOUND'
            }
            if ($root -isnot [string] -or $root.Length -gt 1024 -or
                [string]::IsNullOrWhiteSpace($root)) {
                $s.sdk = 'INVALID_TYPE_OR_VALUE'
                Stop-WfracB1 'SDK_VALUE_INVALID'
            }
            $s.sdk = 'PRESENT_UNREVIEWED'
        } finally {
            try { Close-WfracB1Key $k }
            finally { Close-WfracB1Key $h }
        }
        if ($s.cleanup -ne 'OK') { Stop-WfracB1 'DISPOSE_ERROR' }

        Assert-WfracB1Budget
        $s.field = 'NONE'
        Microsoft.PowerShell.Utility\New-Variable -Scope Global -Name 'WfracB1SdkRootLocal' -Value $root -ErrorAction Stop
        $s.retained = 'YES'
    } catch {
        if ($s.stop -eq 'NONE') {
            $category = 'READ_OR_LOCAL_ERROR'
            $e = $_.Exception
            for ($j = 0; $j -lt 4 -and $null -ne $e; $j++) {
                if ($e -is [System.UnauthorizedAccessException] -or
                    $e -is [System.Security.SecurityException]) {
                    $category = 'ACCESS_DENIED'
                    break
                }
                $e = $e.InnerException
            }
            $s.stop = $category
            if ($s.field -ne 'NONE' -and $s[$s.field] -eq 'NOT_READ') {
                $s[$s.field] = $category
            }
        }
    } finally {
        $root = $null
        $end = [DateTimeOffset]::Now
        $elapsed = $sw.Elapsed.TotalMilliseconds
        $wallElapsed = ($end - $start).TotalSeconds
        if ($wallElapsed -lt 0 -and $s.stop -eq 'NONE') {
            $s.stop = 'CLOCK_ANOMALY'
        }
        if (($elapsed -ge 30000 -or $wallElapsed -ge 30) -and $s.stop -eq 'NONE') {
            $s.stop = 'LIMIT_REACHED'
        }
        if ($s.cleanup -ne 'OK' -and $s.stop -eq 'NONE') {
            $s.stop = 'DISPOSE_ERROR'
        }
        $stamp = $end.ToString('o', [Globalization.CultureInfo]::InvariantCulture)
        $ms = $elapsed.ToString('F0', [Globalization.CultureInfo]::InvariantCulture)
        $lines = @(
            'repo=masini1491/esp32-wfrac-local-bridge; base=68a2be0cc1491653ad83d7646f6ddca044647f5a; recipe=B1-EXACT-D1'
            "operator=USER; context=$($s.context); observation=$stamp"
            "CurrentBuildNumber=$($s.build); value=$($s.buildValue)"
            "UBR=$($s.ubr); value=$($s.ubrValue)"
            "KitsRoot10=$($s.sdk); raw_local_retained=$($s.retained)"
            "base_calls=$($s.baseCalls); key_calls=$($s.keyCalls); value_calls=$($s.valueCalls); dispose_attempts=$($s.disposeAttempts); dispose_ok=$($s.disposeOK); directories=0; files=0; hash_bytes=0; block_elapsed_ms=$ms"
            "stop=$($s.stop); cleanup=$($s.cleanup); receipt_rows=7; receipt_utf8_lf_bytes=0000"
        )
        $body = [string]::Join([string][char]10, $lines) + [char]10
        $bytes = [System.Text.Encoding]::UTF8.GetByteCount($body)
        if ($bytes -le 3500) {
            $body = $body.Replace('receipt_utf8_lf_bytes=0000',
                ('receipt_utf8_lf_bytes=' + $bytes.ToString('D4', [Globalization.CultureInfo]::InvariantCulture)))
            Microsoft.PowerShell.Utility\Write-Output -NoEnumerate ($body.TrimEnd([char]10))
        } else {
            Microsoft.PowerShell.Utility\Write-Output 'STOP: RECEIPT_LIMIT; preserve local evidence; no retry.'
        }
    }
}
```

## 4. Acceptance and stop interpretation

- OBSERVED build/UBR are passive local Registry values, not authenticated OS provenance; build drift stops all following reads.
- PRESENT_UNREVIEWED means a returned nonblank string within candidate post-return length cap, not an existing or trusted path. No follow-up filesystem access or registry fallback. NOT_FOUND_IN_APPROVED_SCOPE is not proof SDK/VS absent.
- Stop NONE plus cleanup OK and complete three values only indicates recipe observations, subject to manual context, budget and receipt review; missing, partial, over-budget, disposal error or ambiguous evidence => STOP / incomplete, no retry. Receipt does not assert global absence of handles or prove a race-free snapshot.
- On a call crossing budget, cleanup remains necessary; no new reads after guard failure. If operator observes timeout/blocking/interruption, do not start another invocation; report partial evidence, never assert disposed if not observed. The 20 s pre-read guard is conservative candidate only, not 30 s hard enforcement; wall anomaly checks limited. User manual timing determines total operator budget.
- Append eighth sanitized operator row with exact approved commit SHA, ordinary context confirmation, full elapsed seconds (including prep and sanitization), receipt total size/rows and actual STOP reason if needed. No output beyond bound or raw SDK string.
- Keep I-B2 and I-B3 separately reviewed/admitted after actual user-confirmed trusted roots and literal paths. No alternate view, no new research, no implicit budget reset, no test or tool execution. All NF-03–07, provenance, control/clock/resource, fixture/first-parser/handoff blockers retained. E1 B NOT APPROVED; V1–V5/E2–E5/B2c NOT_ADMITTED, Hot EMPTY; Stage 3 PARKED/BLOCKED, Gate A PENDING/UNPROVEN, Gate B HOLD, library PRESERVED.

## 5. Independent review request

Review the exact literal block against approved field/view/order, no output of returned data, no implicit path use, no extra registry value reads, refusal behavior, ordinary context, trusted runtime assumptions, bounded receipt and cumulative budget, handle disposal even on partial failure and local variable retention/collision. Check PowerShell 7 syntax and .NET API semantics by inspection only; if anything requires new source acquisition or execution, report the gap instead of running it. Assess post-return length limitation, exceptions and interruption, elapsed guard and manual budget, sanitized evidence and scope. Distinguish design acceptance, eligibility for explicit B1 execution approval and actual observations. No test, host probe, file mutation, workflow dispatch or further acquisition by reviewer.
