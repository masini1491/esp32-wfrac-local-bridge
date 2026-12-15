# Identity / registration

## V2 共用帳戶

Opt-in verifier session 綁定原 binding instance、identity generation、端點、DeviceState 與 SchemeCache。caller 須維持物件及 host 生命週期並序列化存取。有效讀回可恢復 profile 資格；V2 仍依賴 bootstrap MAC。此關聯不提供 authentication、實體因果或註冊授權。

Portable binding 分別保存 caller 提供的 client ID 與 bootstrap 回傳的 airconId／可選 MAC，並要求 status airconId 與 bootstrap 精確一致。這是 PROJECT_POLICY，不是 authentication；不執行註冊或刪除。

[V2 來源與限制](../sources/mitsubishi-wf-rac-integration.md#account-management-v2)。下文自行管理帳戶槽的生命週期限 V1。V2 的更新與刪除指向 App 和其他客戶端共用的模組帳戶。移除單一客戶端時刪除此帳戶可能使所有人失去存取權。不得自動刪除、註冊或遷移。模組 MAC 取自 getDeviceInfo 的 `contents.macAddress`，保留原格式。它不提供身分認證，也不能由特定樣本推定所有 airconId 都等於 MAC。客戶端身分與 deviceId 須分別保留。

**PROJECT_POLICY / INFERRED**：Portable binding 提供 build-only 的同 endpoint 身分綁定，獨立 opt-in verifier 由 caller 明確派送並排程讀回。兩者保守要求 HTTP 200／result 0，讀回另要求精確 status airconId 與雙 CRC。MAC 只來自 bootstrap，不由 airconId 推論。caller 關聯不代表 authentication、freshness 或實體致動；R4-C 顯式 profiled runtime 先取得 bootstrap，再把有效觀測與既有 identity generation 和 confirmed scheme 關聯。身分或 scheme 改變後退休舊生命週期，舊命令不再派送。Legacy caller 維持既有行為，正式產品接線、註冊及硬體驗證仍待後續階段。

## Scope

Identity、Operator ID、account table ownership 與 registration lifecycle。

## Authoritative project conclusions

- MAC Address、Device ID、Aircon ID、Operator ID 必須分離。`deviceId` 是 stable、non-empty、opaque client identifier，不等於 MAC／Aircon ID，UUID 不是 universal requirement。
- `getDeviceInfo` 不需預先知道 Aircon ID；canonical Aircon ID 是 device-reported `airconId`。
- Self-managed 模式持久化自身 Operator ID 並使用 `updateAccountInfo`／`deleteAccountInfo`；mirror 模式使用既有 Operator ID，不自行 register/deregister。`accountId = operatorId` 為 strong corroboration。
- Portable `updateAccountInfo`／`deleteAccountInfo` request builders 已 software implemented；兩者固定以 `ApiClientContext.operator_id` 序列化 `accountId`，不接受獨立 accountId。update 的 `remote=0` 是 observed upstream／project compatibility value，不代表 remote semantics 已完整理解。
- 觀察 account slots 上限為 4；`remoteList` 不可靠，不得自動刪除未知 accounts，只管理自己的 Operator ID。正常 reboot 不應自動 deregister。`aws` bypass 不是 project architecture。
- `result = 2` 只可在 command context 解讀；expires lifecycle、remote 完整語意與 timezone effect 仍未知。時間細節見 [timestamp-time.md](timestamp-time.md)。
- `CONFIRMED_LOCAL`：Windows PC 成功 mirror-style `setAirconStat` write 使用 opaque client `deviceId` 與既有 Operator ID；response `updatedBy=pc-probe`。這不保存 exact identity，也不驗證第二 remote UUID identity、self-managed registration 或 registration lifecycle。見 [2026-09-02 PC local evidence](../sources/local-wfrac-pc-validation-2026-09-02.md)。

## High-risk invariants

不得把四種 identity 合併、把 accountId 當第五種 identity，或把 upstream registration evidence 宣稱為 local validation。

## Known unknowns / pending validation

Operator ID generation/persistence、self-managed/mirror runtime selection、registration response parsing、Device-specific hidden semantics、remote `0/1`、expires calculation／refresh、registration expiry recovery：`UNKNOWN`／`HARDWARE_TEST_PENDING`。

## Related machine-readable contract

`identity_and_registration`、`result_and_error_taxonomy`。

## Provenance pointers

見 [mitsubishi-wf-rac-integration.md](../sources/mitsubishi-wf-rac-integration.md) 與 [homebridge-mhi-wfrac.md](../sources/homebridge-mhi-wfrac.md)。
