# URIToken Voucher - Xahau HandyHook Collection

## Overview

The **URIToken Voucher** is a two-hook set that lets anyone gift a URIToken as a voucher.
The creator locks one URIToken on the hook account. The claim account claims the URIToken by
sending an Invoke with the URIToken ID. No voucher keypair or signed claim Blob is needed.

- **Create**: The creator remits one URIToken to the hook account, optionally with a 20-byte `DEST` account ID. The hook locks the URIToken under its URIToken ID.
- **Claim**: The claim account sends an Invoke with a 32-byte `ID` (the URIToken ID). The hook checks the voucher and emits a Remit that sends the locked URIToken to the Invoke sender.
- **Recovery**: If the emitted Remit fails or expires, the callback restores the voucher so it can be claimed again.
- **Admin controls**: `CAP` (voucher count per account), `CRT` (pause creation) and `CLM` (pause claiming).
- **Counters**: Global `created` and `claimed` totals, plus per-account create and claim counts.
- No developer fee.

Author: @Handy_4ndy - Xahau HandyHook Collection

## Credits

- **Satish (technotip)** wrote the original Xahau XAH Voucher hooks, which lock and distribute XAH with a bearer voucher. This set adapts that voucher logic to URITokens claimed by the claim account with the URIToken ID. Source: [technotip/Voucher](https://github.com/technotip/Voucher). See also the [Xaman Voucher xApp announcement](https://xaman.app/blog/introducing-the-voucher-xapp-gifting-crypto-on-xahau).

## The Hooks

| Slot | Hook | Trigger | Role |
| --- | --- | --- | --- |
| 0 | UriTokenVoucherClaim | Invoke only | Claims vouchers, admin configuration, callback recovery |
| 1 | UriTokenVoucherCreate | Remit only | Locks one URIToken into a voucher |

Both hooks must be installed on the same account, in this slot order, with the same default HookNamespace.

## Folder Layout

```
URITokenVoucher/
  README.md                  this file
  UriTokenVoucherClaim/
    UriTokenVoucherClaim.c
    UriTokenVoucherClaim.wasm
    hookapi.h extern.h macro.h sfcodes.h error.h date.h
  UriTokenVoucherCreate/
    UriTokenVoucherCreate.c
    UriTokenVoucherCreate.wasm
    hookapi.h extern.h macro.h sfcodes.h error.h date.h
```

Each folder holds its own copy of the six headers. Build with those exact files.

## Installation

Install both hooks with one SetHook transaction on the account that will hold the vouchers.

| Slot | Field | Value |
| --- | --- | --- |
| 0 | CreateCode | Contents of UriTokenVoucherClaim/UriTokenVoucherClaim.wasm (hex) |
| 0 | HookOn | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFFFFFFFFFFFFFBFFFFF (Invoke only) |
| 0 | HookParameters | Optional `ADMIN` (41444D494E), 20-byte account ID. If omitted, the hook account is the admin. |
| 1 | CreateCode | Contents of UriTokenVoucherCreate/UriTokenVoucherCreate.wasm (hex) |
| 1 | HookOn | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFFFFFFFFFFFFBFFFFF (Remit only) |
| 1 | HookParameters | None |
| Both | HookNamespace | The same 32-byte value on both slots. Recommended: 0178F6938BA1FF344521057DAE26C04F2728F32BD2F915B109371B2131ACFF37 |
| Both | HookApiVersion | 0 |
| Both | Flags | 1 (hsfOverride) |

These are the HookOn values used for the tested build. Check both values before submitting.

After install, the admin must send the first configuration Invoke (see Admin Configuration). Until then, creates and claims are rejected with "Configuration not set."

## How It Works

### 1. Admin Configuration

The admin sends an Invoke to the hook account without an `ID` parameter, with all three parameters:

| Parameter | Hex Name | Size | Format | Description |
| --- | --- | --- | --- | --- |
| `CAP` | 434150 | 8 bytes | uint64 big-endian | Max vouchers per account per 500000-ledger window, counted separately for creating and claiming. 0 = unlimited. |
| `CRT` | 435254 | 1 byte | 00 or 01 | 01 = voucher creation enabled, 00 = creation paused |
| `CLM` | 434C4D | 1 byte | 00 or 01 | 01 = voucher claiming enabled, 00 = claiming paused |

The first admin configuration Invoke also sets the global `TOTAL` counters (created and claimed) to 0.

Example: CAP = 100, creation and claiming enabled.

```json
{
  "TransactionType": "Invoke",
  "Account": "rAdminAccount...",
  "Destination": "rVoucherHookAccount...",
  "HookParameters": [
    { "HookParameter": { "HookParameterName": "434150", "HookParameterValue": "0000000000000064" } },
    { "HookParameter": { "HookParameterName": "435254", "HookParameterValue": "01" } },
    { "HookParameter": { "HookParameterName": "434C4D", "HookParameterValue": "01" } }
  ]
}
```

### 2. Create a Voucher

Send a Remit to the hook account that moves exactly one URIToken. Add the optional HookParameter `DEST` to limit the claim to one account.

| Parameter | Hex Name | Size | Description |
| --- | --- | --- | --- |
| `DEST` | 44455354 | 20 bytes | Optional. Account ID of the only account allowed to claim. Must not be the hook account and must not be all zeros. If omitted, any account other than the hook account may claim. |

The Remit must not carry XAH or IOU amounts, must not mint a URIToken, and must use only canonical flags.

```json
{
  "TransactionType": "Remit",
  "Account": "rCreator...",
  "Destination": "rVoucherHookAccount...",
  "URITokenIDs": [ "URITokenID to gift..." ],
  "HookParameters": [
    { "HookParameter": { "HookParameterName": "44455354", "HookParameterValue": "20-byte account ID allowed to claim (optional)" } }
  ]
}
```

Note on empty `DEST`: on Xahau, a `DEST` HookParameter that is present but empty (0 bytes) makes `otxn_param()` return `DOESNT_EXIST` (-5). The hook therefore treats an empty `DEST` exactly like an omitted `DEST` and creates an open voucher that any account may claim.

Remits where the hook account is only listed in `sfInform` and is not the destination are ignored.

### 3. Claim a Voucher

The claim account sends an Invoke to the hook account with the 32-byte URIToken ID in `ID`:

| Parameter | Hex Name | Size | Description |
| --- | --- | --- | --- |
| `ID` | 4944 | 32 bytes | URIToken ID of the voucher to claim |

```json
{
  "TransactionType": "Invoke",
  "Account": "rClaimAccount...",
  "Destination": "rVoucherHookAccount...",
  "HookParameters": [
    { "HookParameter": { "HookParameterName": "4944", "HookParameterValue": "32-byte URIToken ID" } }
  ]
}
```

The hook checks the voucher, marks it pending, and emits a Remit that sends the locked URIToken from the hook account to the account that submitted the Invoke. The URIToken always goes to the Invoke sender, so a relayer cannot claim on behalf of another account. The hook account itself cannot claim.

- If the voucher was created with `DEST`, only that account can claim it.
- If the voucher was created without `DEST`, any account other than the hook account can claim it.

Before emitting the Remit, the hook checks that the claim account exists and does not have `lsfRequireDestTag` (0x00020000), `lsfDisallowIncomingRemit` (0x80000000) or `lsfDepositAuth` (0x01000000) set, so a claim that cannot be delivered is rejected before any emit fee is spent.

### 4. Callback Recovery

While the emitted Remit is in flight, the voucher holds a 21-byte pending sentinel, which blocks a second claim of the same voucher and re-creation under the same URIToken ID.

If the emitted Remit fails or expires, cbak deletes the recovery record first, restores the 20-byte voucher in place, and rolls back the global claimed counter and the claimer total claimed count. The claimer window claim count stays charged against `CAP`, so repeated failing claims cannot drain the hook account's emit fees without limit.

## State Management

All state lives on the hook account. The hook reads its own account with hook_account(), so no account ID is hardcoded.

| Namespace | Key | Value |
| --- | --- | --- |
| Default HookNamespace (shared by both slots) | 32-byte URIToken ID | Active voucher: 20-byte allowed destination, or 20 zero bytes for an open voucher. Pending emit: 21 bytes (0x01 + allowed destination). |
| Callback recovery: B15D6DF18458F7EF881AFDB07D6B7B9B73B39B32F06C55FB2AA4C7E7D8B143C8 | 32-byte emitted Remit hash | 72 bytes: URIToken ID (32) + allowed destination (20) + claimer (20), removed by cbak |
| Config: E49C41A84DA9D7BF80CA1FF7015ADFA4ABD8D60F9D4ABC12572B7E2E328C8A33 | LIMIT | 10 bytes: cap (8) + crt (1) + clm (1) |
| Per-account limits: A482E1A5B7A905A6F0BE7CDC837F0FE6925D6324F98EFBAE2D1AF9A24DAA41AB | 20-byte account ID padded to 32 bytes | 40 bytes: total created (8), total claimed (8), window created (8), window claimed (8), create window start ledger (4), claim window start ledger (4) |
| Global totals: 84ECBE4ADC847679C05B0EBBCA347BC84D44AEB56B2D252C84930ECB11C6BCCD | TOTAL | 16 bytes: created (8) + claimed (8) |

The config, limit, totals and callback recovery namespaces are fixed dedicated values compiled into both hooks. Do not change them, or existing configuration and counters will no longer be found.

## Success Messages

- URIToken Voucher Create: Voucher created.
- URIToken Voucher Create: Non-Remit transaction ignored.
- URIToken Voucher Create: Outgoing Remit accepted.
- URIToken Voucher Create: Not destination, ignoring.
- URIToken Voucher Claim: Voucher claimed and URIToken emitted.
- URIToken Voucher Claim: Configuration updated.
- URIToken Voucher Claim: Callback complete.
- URIToken Voucher Claim: Non-Invoke transaction ignored.
- URIToken Voucher Claim: Outgoing Invoke accepted.

## Error Messages

UriTokenVoucherCreate:
- URIToken Voucher Create: Configuration not set.
- URIToken Voucher Create: Voucher creation is paused.
- URIToken Voucher Create: Transaction flags are not supported.
- URIToken Voucher Create: Could not load transaction slot.
- URIToken Voucher Create: Only URITokens are accepted, no XAH or IOUs.
- URIToken Voucher Create: Minting inside voucher create is not allowed.
- URIToken Voucher Create: Send exactly one URIToken per voucher.
- URIToken Voucher Create: DEST must be a 20-byte account ID.
- URIToken Voucher Create: DEST cannot be the hook account.
- URIToken Voucher Create: DEST cannot be all zeros.
- URIToken Voucher Create: Voucher already exists.
- URIToken Voucher Create: Creator voucher limit reached.
- URIToken Voucher Create: Failed to update creator limit.
- URIToken Voucher Create: Failed to update global totals.
- URIToken Voucher Create: Failed to store voucher.

UriTokenVoucherClaim:
- URIToken Voucher Claim: Missing ID parameter or unauthorized admin.
- URIToken Voucher Claim: Provide an 8-byte CAP parameter.
- URIToken Voucher Claim: Provide CRT as 0 or 1.
- URIToken Voucher Claim: Provide CLM as 0 or 1.
- URIToken Voucher Claim: Failed to save configuration.
- URIToken Voucher Claim: Failed to initialize global totals.
- URIToken Voucher Claim: ID must be a 32-byte URIToken ID.
- URIToken Voucher Claim: Invoke destination must be the hook account.
- URIToken Voucher Claim: Hook account cannot claim vouchers.
- URIToken Voucher Claim: Configuration not set.
- URIToken Voucher Claim: Voucher claiming is paused.
- URIToken Voucher Claim: Voucher claim already pending.
- URIToken Voucher Claim: Voucher not found or already claimed.
- URIToken Voucher Claim: Caller is not authorized to claim this voucher.
- URIToken Voucher Claim: Failed to compute claimer keylet.
- URIToken Voucher Claim: Claimer account does not exist.
- URIToken Voucher Claim: Claimer requires a destination tag.
- URIToken Voucher Claim: Claimer disallows incoming Remit.
- URIToken Voucher Claim: Claimer has DepositAuth enabled.
- URIToken Voucher Claim: Claimer claim limit reached.
- URIToken Voucher Claim: Failed to update claimer limit.
- URIToken Voucher Claim: Failed to update global totals.
- URIToken Voucher Claim: Failed to build emit details.
- URIToken Voucher Claim: Failed to calculate emit fee.
- URIToken Voucher Claim: Failed to emit URIToken Remit.
- URIToken Voucher Claim: Failed to mark voucher pending.
- URIToken Voucher Claim: Failed to store callback recovery state.

## Notes

- **Open vouchers:** An open voucher (created without `DEST`, or with an empty `DEST`) can be claimed by the first account that sends the Invoke with its URIToken ID. URIToken IDs are visible on-ledger, so use `DEST` whenever a voucher is meant for one specific account.
- There is no voucher expiry and no creator refund. A locked URIToken stays on the hook account until it is claimed.
- The hook account pays the emitted Remit fee and holds the owner reserve of each locked URIToken while it waits to be claimed.

## Hook Hashes

| Slot | Hook | Bytes | Guard | HookHash |
| --- | --- | --- | --- | --- |
| 0 | UriTokenVoucherClaim.wasm | 7243 | pass | 43DCC80713F3D839CB4E316E0014A66928ACEC51DEE6B3A639D60160269CD0AB |
| 1 | UriTokenVoucherCreate.wasm | 3900 | pass | FCF9B3084ACC8ED4F70CCA89D3E23E74EBFD05C0963F1645DFCC77F15D0EED85 |

Test on Xahau Testnet before any mainnet deployment.
