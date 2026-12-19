//**************************************************************
// URI Token Voucher Create Hook (UVR) - Xahau HandyHook Collection
// Author: @Handy_4ndy
// Credit: Voucher logic by Satish (technotip), https://github.com/technotip/Voucher
// Claim Blob: Wietse Wind, https://gist.github.com/WietseWind/5c3dfe291dd23bf2ca65edc39216dd42
// Locks one URIToken sent by Remit as a voucher keyed by the VC public key.
//**************************************************************
#include "hookapi.h"

#ifndef ttREMIT
#define ttREMIT 95
#endif

#ifndef sfURITokenIDs
#define sfURITokenIDs ((19U << 16U) + 99U)
#endif

#ifndef sfAmounts
#define sfAmounts ((15U << 16U) + 92U)
#endif

#ifndef sfMintURIToken
#define sfMintURIToken ((14U << 16U) + 92U)
#endif

#define WINDOW_LEDGERS 500000U

static const uint8_t CONFIG_NS[32] = {
    0xB2U, 0xD3U, 0xBDU, 0xCBU, 0xC0U, 0xA6U, 0x48U, 0x0EU,
    0x33U, 0x47U, 0x1CU, 0x4BU, 0x68U, 0x69U, 0xABU, 0x3AU,
    0x08U, 0xF1U, 0xD5U, 0xE1U, 0x07U, 0x1AU, 0x40U, 0x10U,
    0xB4U, 0xA4U, 0xFCU, 0xB9U, 0x41U, 0x14U, 0xA9U, 0xA5U
};

static const uint8_t LIMIT_NS[32] = {
    0x9AU, 0x16U, 0xB2U, 0xD0U, 0x6FU, 0x56U, 0xD8U, 0x9FU,
    0x3EU, 0x1FU, 0x02U, 0xF1U, 0x82U, 0x55U, 0x5DU, 0x7CU,
    0xACU, 0xA9U, 0xC8U, 0x01U, 0x7AU, 0x09U, 0xE4U, 0x92U,
    0x19U, 0x10U, 0x96U, 0xD6U, 0xA4U, 0xBFU, 0x49U, 0x38U
};

static const uint8_t TOTAL_NS[32] = {
    0x98U, 0x12U, 0x11U, 0xA2U, 0xEBU, 0xFAU, 0x54U, 0x32U,
    0xD2U, 0x72U, 0x81U, 0x81U, 0x8EU, 0xB5U, 0xDBU, 0x83U,
    0x7EU, 0xCDU, 0x3CU, 0x35U, 0x88U, 0x0CU, 0x1EU, 0xADU,
    0xFCU, 0xDFU, 0x17U, 0xA7U, 0x4AU, 0x34U, 0x11U, 0x0FU
};

static const uint8_t KEY_LIMIT[32] = {
    0x4CU, 0x49U, 0x4DU, 0x49U, 0x54U, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0
};

static const uint8_t KEY_TOTAL[32] = {
    0x54U, 0x4FU, 0x54U, 0x41U, 0x4CU, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0
};

int64_t hook(uint32_t reserved) {
    _g(1, 1);

    if (otxn_type() != ttREMIT)
        accept(SBUF("URI Voucher Create: Non-Remit transaction ignored."), __LINE__);

    uint8_t hook_acc[20];
    hook_account(SBUF(hook_acc));

    uint8_t otx_acc[20];
    otxn_field(SBUF(otx_acc), sfAccount);

    if (BUFFER_EQUAL_20(hook_acc, otx_acc))
        accept(SBUF("URI Voucher Create: Outgoing Remit accepted."), __LINE__);

    // Ignore Remits where hook_acc is only informed and not the destination
    uint8_t dst_acc[20];
    if (otxn_field(SBUF(dst_acc), sfDestination) != 20 || !BUFFER_EQUAL_20(dst_acc, hook_acc))
        accept(SBUF("URI Voucher Create: Not destination of Remit, ignored."), __LINE__);

    // Load configuration
    uint8_t cfg_buf[10];
    if (state_foreign(SBUF(cfg_buf), (uint32_t)KEY_LIMIT, 32, (uint32_t)CONFIG_NS, 32, SBUF(hook_acc)) != 10)
        rollback(SBUF("URI Voucher Create: Configuration not set."), __LINE__);

    uint64_t cap = UINT64_FROM_BUF(cfg_buf);
    uint8_t crt = cfg_buf[8];
    if (crt != 1U)
        rollback(SBUF("URI Voucher Create: Voucher creation is paused."), __LINE__);

    // Reject unsupported flags (allow 0 or tfFullyCanonicalSig)
    uint8_t flags_buf[4];
    if (otxn_field(SBUF(flags_buf), sfFlags) == 4) {
        uint32_t flags = UINT32_FROM_BUF(flags_buf);
        if ((flags & ~0x80000000U) != 0U)
            rollback(SBUF("URI Voucher Create: Transaction flags are not supported."), __LINE__);
    }

    // Reject XAH/IOU amounts and inline minting
    if (otxn_slot(1) < 0)
        rollback(SBUF("URI Voucher Create: Could not load transaction slot."), __LINE__);

    if (slot_subfield(1, sfAmounts, 2) >= 0)
        rollback(SBUF("URI Voucher Create: Only URITokens are accepted, no XAH or IOUs."), __LINE__);

    if (slot_subfield(1, sfMintURIToken, 2) >= 0)
        rollback(SBUF("URI Voucher Create: Minting inside voucher create is not allowed."), __LINE__);

    // Extract exactly one 32-byte URITokenID (1-byte VL prefix 0x20 + 32 bytes)
    uint8_t uri_vl[34];
    if (otxn_field(SBUF(uri_vl), sfURITokenIDs) != 33 || uri_vl[0] != 32U)
        rollback(SBUF("URI Voucher Create: Send exactly one URIToken per voucher."), __LINE__);

    uint8_t *uritoken_id = uri_vl + 1;

    // Read 33-byte Ed25519 voucher public key from HookParameter VC
    uint8_t p_vc[2] = { 0x56U, 0x43U };
    uint8_t vc_buf[33];
    if (otxn_param(SBUF(vc_buf), SBUF(p_vc)) != 33)
        rollback(SBUF("URI Voucher Create: Provide a 33-byte voucher public key in VC."), __LINE__);

    if (vc_buf[0] != 0xEDU)
        rollback(SBUF("URI Voucher Create: Voucher public key must be Ed25519 (0xED)."), __LINE__);

    uint8_t *voucher_key = vc_buf + 1;
    uint8_t key_or = 0U;
    for (int i = 0; GUARD(33), i < 32; ++i)
        key_or |= voucher_key[i];
    if (key_or == 0U)
        rollback(SBUF("URI Voucher Create: Voucher public key cannot be all zeros."), __LINE__);

    // Prevent overwriting an active (32B) or pending (33B) voucher
    uint8_t existing[33];
    if (state(SBUF(existing), (uint32_t)voucher_key, 32) != DOESNT_EXIST)
        rollback(SBUF("URI Voucher Create: Voucher key already in use."), __LINE__);

    // Build creator limit key (20-byte account ID + 12 zero bytes)
    uint32_t cur_ledger = (uint32_t)ledger_seq();
    uint8_t acc_key[32];
    for (int i = 0; GUARD(21), i < 20; ++i)
        acc_key[i] = otx_acc[i];
    for (int i = 20; GUARD(13), i < 32; ++i)
        acc_key[i] = 0U;

    uint8_t lim_buf[40];
    uint64_t total_created = 0;
    uint64_t total_claimed = 0;
    uint64_t window_created = 0;
    uint64_t window_claimed = 0;
    uint32_t ledger_create = 0;
    uint32_t ledger_claim = 0;

    if (state_foreign(SBUF(lim_buf), SBUF(acc_key), (uint32_t)LIMIT_NS, 32, SBUF(hook_acc)) == 40) {
        total_created  = UINT64_FROM_BUF(lim_buf + 0);
        total_claimed  = UINT64_FROM_BUF(lim_buf + 8);
        window_created = UINT64_FROM_BUF(lim_buf + 16);
        window_claimed = UINT64_FROM_BUF(lim_buf + 24);
        ledger_create  = UINT32_FROM_BUF(lim_buf + 32);
        ledger_claim   = UINT32_FROM_BUF(lim_buf + 36);
    }

    if (ledger_create != 0U && cur_ledger >= ledger_create && (cur_ledger - ledger_create) <= WINDOW_LEDGERS) {
        if (cap > 0U && window_created >= cap)
            rollback(SBUF("URI Voucher Create: Creator voucher limit reached."), __LINE__);
        window_created += 1U;
    } else {
        window_created = 1U;
        ledger_create = cur_ledger;
    }
    total_created += 1U;

    UINT64_TO_BUF(lim_buf + 0,  total_created);
    UINT64_TO_BUF(lim_buf + 8,  total_claimed);
    UINT64_TO_BUF(lim_buf + 16, window_created);
    UINT64_TO_BUF(lim_buf + 24, window_claimed);
    UINT32_TO_BUF(lim_buf + 32, ledger_create);
    UINT32_TO_BUF(lim_buf + 36, ledger_claim);

    if (state_foreign_set(SBUF(lim_buf), SBUF(acc_key), (uint32_t)LIMIT_NS, 32, SBUF(hook_acc)) != 40)
        rollback(SBUF("URI Voucher Create: Failed to update creator limit."), __LINE__);

    // Increment global created counter
    uint8_t total_buf[16];
    uint64_t g_created = 0;
    uint64_t g_claimed = 0;
    if (state_foreign(SBUF(total_buf), (uint32_t)KEY_TOTAL, 32, (uint32_t)TOTAL_NS, 32, SBUF(hook_acc)) == 16) {
        g_created = UINT64_FROM_BUF(total_buf + 0);
        g_claimed = UINT64_FROM_BUF(total_buf + 8);
    }
    g_created += 1U;
    UINT64_TO_BUF(total_buf + 0, g_created);
    UINT64_TO_BUF(total_buf + 8, g_claimed);
    if (state_foreign_set(SBUF(total_buf), (uint32_t)KEY_TOTAL, 32, (uint32_t)TOTAL_NS, 32, SBUF(hook_acc)) != 16)
        rollback(SBUF("URI Voucher Create: Failed to update global totals."), __LINE__);

    // Store URITokenID under voucher key in default namespace
    if (state_set((uint32_t)uritoken_id, 32, (uint32_t)voucher_key, 32) != 32)
        rollback(SBUF("URI Voucher Create: Failed to store voucher."), __LINE__);

    accept(SBUF("URI Voucher Create: Voucher created."), __LINE__);
    return 0;
}
