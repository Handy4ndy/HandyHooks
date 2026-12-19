# URI Token Voucher (UTV) - Xahau HandyHook Collection

## Overview

The **URI Token Voucher** is a two-hook set that lets anyone gift a URIToken as a bearer voucher.
The creator locks one URIToken on the hook account and keeps a voucher keypair. Whoever holds the
voucher private key can claim the URIToken to any destination by signing a claim.

- **Create**: The creator remits one URIToken to the hook account with a 33-byte voucher public key in `VC`. The hook locks the URIToken under that voucher key.
- **Claim**: Anyone, including a relayer, sends an Invoke with a 117-byte signed Blob. The hook checks the signature and emits a Remit that sends the locked URIToken to the destination in the Blob.
- **Recovery**: If the emitted Remit fails or expires, the callback restores the voucher so it can be claimed again.
- **Admin controls**: `CAP` (voucher count per account), `CRT` (pause creation) and `CLM` (pause claiming).
- **Counters**: Global `created` and `claimed` totals, plus per-account create and claim counts.
- No developer fee.

Author: @Handy_4ndy - Xahau HandyHook Collection

## Credits

- **Satish (technotip)** wrote the original Xahau XAH Voucher hooks, which lock and distribute XAH with a bearer voucher keypair. This set adapts that voucher logic to URITokens. Source: [technotip/Voucher](https://github.com/technotip/Voucher). See also the [Xaman Voucher xApp announcement](https://xaman.app/blog/introducing-the-voucher-xapp-gifting-crypto-on-xahau).
- **Wietse Wind** defined the 117-byte claim Blob format used unchanged here: [claim Blob spec](https://gist.github.com/WietseWind/5c3dfe291dd23bf2ca65edc39216dd42).

## The Hooks

| Slot | Hook | Trigger | Role |
| --- | --- | --- | --- |
| 0 | uriVoucherClaim | Invoke only | Claims vouchers, admin configuration, callback recovery |
| 1 | uriVoucherCreate | Remit only | Locks one URIToken into a voucher |

Both hooks must be installed on the same account, in this slot order, with the same default HookNamespace.

## Folder Layout

```
URITokenVoucher/
  README.md                  this file
  uriVoucherClaim/
    uriVoucherClaim.c
    uriVoucherClaim.wasm
    hookapi.h extern.h macro.h sfcodes.h error.h date.h
  uriVoucherCreate/
    uriVoucherCreate.c
    uriVoucherCreate.wasm
    hookapi.h extern.h macro.h sfcodes.h error.h date.h
```

Each folder holds its own copy of the six headers. Build with those exact files.

## Installation

Install both hooks with one SetHook transaction on the account that will hold the vouchers.

| Slot | Field | Value |
| --- | --- | --- |
| 0 | CreateCode | Contents of uriVoucherClaim/uriVoucherClaim.wasm (hex) |
| 0 | HookOn | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFFFFFFFFFFFFFBFFFFF (Invoke only) |
| 0 | HookParameters | Optional `ADMIN` (41444D494E), 20-byte account ID. If omitted, the hook account is the admin. |
| 1 | CreateCode | Contents of uriVoucherCreate/uriVoucherCreate.wasm (hex) |
| 1 | HookOn | FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFFFFFFFFFFFFBFFFFF (Remit only) |
| 1 | HookParameters | None |
| Both | HookNamespace | The same 32-byte value on both slots. Recommended: F058A91C73057029A247ECB8BD5343609A68B41B9AF274A111133A6D5BE37669 (SHA-256 of "uri.voucher.store.v1") |
| Both | HookApiVersion | 0 |
| Both | Flags | 1 (hsfOverride) |

These are the HookOn values used for the tested build. Check both values before submitting.

After install, the admin must send the first configuration Invoke (see Admin Configuration). Until then, creates and claims are rejected with "Configuration not set."

## How It Works

### 1. Admin Configuration

The admin sends an Invoke to the hook account without a claim Blob, with all three parameters:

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

1. Generate a fresh Ed25519 voucher keypair. The public key is 33 bytes: the 0xED prefix plus the 32-byte key. Keep the private key secret. It is the bearer secret for the voucher.
2. Send a Remit to the hook account that moves exactly one URIToken, with HookParameter `VC` set to the 33-byte voucher public key.

| Parameter | Hex Name | Size | Description |
| --- | --- | --- | --- |
| `VC` | 5643 | 33 bytes | Voucher public key (0xED + 32-byte Ed25519 key) |

The Remit must not carry XAH or IOU amounts, must not mint a URIToken, and must use only canonical flags.

```json
{
  "TransactionType": "Remit",
  "Account": "rCreator...",
  "Destination": "rVoucherHookAccount...",
  "URITokenIDs": [ "URITokenID to gift..." ],
  "HookParameters": [
    { "HookParameter": { "HookParameterName": "5643", "HookParameterValue": "ED + 32-byte voucher public key" } }
  ]
}
```

The creator can then share the voucher private key with the recipient, for example as a link or QR code.

### 3. Claim a Voucher

The claimer, or a relayer acting for them, signs the 33-byte voucher public key plus the 20-byte destination account ID with the voucher private key, and sends an Invoke to the hook account with the 117-byte Blob:

| Bytes | Size | Content |
| --- | --- | --- |
| 0 to 63 | 64 bytes | Ed25519 signature over bytes 64 to 116 |
| 64 to 96 | 33 bytes | Voucher public key |
| 97 to 116 | 20 bytes | Destination account ID |

```json
{
  "TransactionType": "Invoke",
  "Account": "rAnyone...",
  "Destination": "rVoucherHookAccount...",
  "Blob": "64-byte signature + 33-byte voucher public key + 20-byte destination"
}
```

The hook checks the signature, deletes the voucher, and emits a Remit that sends the locked URIToken from the hook account to the destination. The destination cannot be the hook account itself.

Because the signature covers the destination, nobody can redirect a claim they see. A relayer can submit the claim but cannot change where the URIToken goes.

### 4. Callback Recovery

If the emitted Remit fails (for example tecNO_PERMISSION when the destination has DisallowIncomingRemit set) or expires, cbak restores the voucher entry and rolls back the global claimed counter and the destination claim count. The voucher can then be claimed again to a destination that accepts Remits.

## State Management

All state lives on the hook account. The hook reads its own account with hook_account(), so no account ID is hardcoded.

| Namespace | Key | Value |
| --- | --- | --- |
| Default HookNamespace (shared by both slots) | 32-byte voucher key (public key bytes 1 to 32) | 32-byte URITokenID |
| Default HookNamespace | 32-byte emitted Remit hash | 84 bytes: voucher key (32) + URITokenID (32) + destination (20), removed by cbak |
| Config: B2D3BDCBC0A6480E33471C4B6869AB3A08F1D5E1071A4010B4A4FCB94114A9A5 | LIMIT | 10 bytes: cap (8) + crt (1) + clm (1) |
| Per-account limits: 9A16B2D06F56D89F3E1F02F182555D7CACA9C8017A09E492191096D6A4BF4938 | 20-byte account ID padded to 32 bytes | 40 bytes: total created (8), total claimed (8), window created (8), window claimed (8), create window start ledger (4), claim window start ledger (4) |
| Global totals: 981211A2EBFA5432D27281818EB5DB837ECD3C35880C1EADFCDF17A74A34110F | TOTAL | 16 bytes: created (8) + claimed (8) |

The config, limit and totals namespaces are fixed and are derived from "uri.voucher.config.v1", "uri.voucher.limit.v1" and "uri.voucher.total.v1".

## Success Messages

- URI Voucher Create: Voucher created.
- URI Voucher Create: Non-Remit transaction ignored.
- URI Voucher Create: Outgoing Remit accepted.
- URI Voucher Claim: Voucher claimed and URIToken emitted.
- URI Voucher Claim: Configuration updated.
- URI Voucher Claim: Callback complete.
- URI Voucher Claim: Non-Invoke transaction ignored.

## Error Messages

uriVoucherCreate:
- URI Voucher Create: Configuration not set.
- URI Voucher Create: Voucher creation is paused.
- URI Voucher Create: Transaction flags are not supported.
- URI Voucher Create: Could not load transaction slot.
- URI Voucher Create: Only URITokens are accepted, no XAH or IOUs.
- URI Voucher Create: Minting inside voucher create is not allowed.
- URI Voucher Create: Send exactly one URIToken per voucher.
- URI Voucher Create: Provide a 33-byte voucher public key in VC.
- URI Voucher Create: Voucher public key must be Ed25519 (0xED).
- URI Voucher Create: Voucher public key cannot be all zeros.
- URI Voucher Create: Voucher key already in use.
- URI Voucher Create: Creator voucher limit reached.
- URI Voucher Create: Failed to update creator limit.
- URI Voucher Create: Failed to update global totals.
- URI Voucher Create: Failed to store voucher.

uriVoucherClaim:
- URI Voucher Claim: Invalid claim blob or unauthorized admin.
- URI Voucher Claim: Provide an 8-byte CAP parameter.
- URI Voucher Claim: Provide CRT as 0 or 1.
- URI Voucher Claim: Provide CLM as 0 or 1.
- URI Voucher Claim: Failed to save configuration.
- URI Voucher Claim: Failed to initialize global totals.
- URI Voucher Claim: Configuration not set.
- URI Voucher Claim: Voucher claiming is paused.
- URI Voucher Claim: Destination cannot be the hook account.
- URI Voucher Claim: Voucher public key must be Ed25519 (0xED).
- URI Voucher Claim: Voucher public key cannot be all zeros.
- URI Voucher Claim: Invalid voucher signature.
- URI Voucher Claim: Failed to compute destination keylet.
- URI Voucher Claim: Destination account does not exist.
- URI Voucher Claim: Destination requires a destination tag.
- URI Voucher Claim: Destination disallows incoming Remit.
- URI Voucher Claim: Voucher claim already pending.
- URI Voucher Claim: Voucher not found or already claimed.
- URI Voucher Claim: Destination claim limit reached.
- URI Voucher Claim: Failed to update destination limit.
- URI Voucher Claim: Failed to update global totals.
- URI Voucher Claim: Failed to build emit details.
- URI Voucher Claim: Failed to calculate emit fee.
- URI Voucher Claim: Failed to emit URIToken Remit.
- URI Voucher Claim: Failed to mark voucher pending.
- URI Voucher Claim: Failed to store callback recovery state.

## Notes

- **Single-use Ed25519 keypairs (important):** To stay compatible with Wietse Wind's 117-byte Xaman Voucher Blob format, the 64-byte Ed25519 signature signs only `pubkey[33] || dest_acc[20]` (no hook account, network ID, or URITokenID). Always generate a fresh, single-use Ed25519 keypair for each voucher and never reuse a keypair across vouchers, hook accounts, or networks.
- **Callback recovery namespace (TEMP_NS):** `1C6F9324784AC53945B3E3428A0294F95A3B501088732250DBC85177F03B0D4F` (SHA-256 of `uri.voucher.temp.v1`) stores 84-byte in-flight recovery records while the active voucher slot holds a 33-byte pending sentinel (`0x01 || URITokenID`). On emit failure, `cbak()` deletes the `TEMP_NS` entry first, restores the 32-byte voucher in-place, rolls back `TOTAL.claimed` and `dest.total_claimed`, and keeps `dest.window_claimed` charged against `CAP`.

- There is no voucher expiry and no creator refund. A locked URIToken stays on the hook account until it is claimed.
- The voucher private key is a bearer secret. Anyone who has it can claim the URIToken.
- The hook account pays the emitted Remit fee and holds the owner reserve of each locked URIToken while it waits to be claimed.

## Hook Hashes

| Slot | Hook | Bytes | Guard | HookHash |
| --- | --- | --- | --- | --- |
| 0 | uriVoucherClaim.wasm | 7096 | pass | F1ACBF2E500D5DFECCFD4B39840E8875D6CCF53DDFBF9C9686D72699F69DC470 |
| 1 | uriVoucherCreate.wasm | 3768 | pass | 0482C451087C9DF1E24C8AD0AA98682BDC3F214BBDA2F6F79383E852A43BFEAF |

Test on Xahau Testnet before any mainnet deployment.
