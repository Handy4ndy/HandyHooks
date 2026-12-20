//**************************************************************
// Xahau Hook: URIToken Voucher Create
// Author: @Handy_4ndy
//
// Original Xahau voucher logic by Satish (technotip):
// https://github.com/technotip/Voucher
//
// Locks a single URIToken sent via Remit into a voucher keyed
// by its URITokenID. An optional 20-byte DEST parameter limits
// the claim to one account. Without DEST anyone may claim.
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

// Dedicated config namespace hash (fixed, do not change)
static const uint8_t CONFIG_NS[32] = {
    0xE4U, 0x9CU, 0x41U, 0xA8U, 0x4DU, 0xA9U, 0xD7U, 0xBFU,
    0x80U, 0xCAU, 0x1FU, 0xF7U, 0x01U, 0x5AU, 0xDFU, 0xA4U,
    0xABU, 0xD8U, 0xD6U, 0x0FU, 0x9DU, 0x4AU, 0xBCU, 0x12U,
    0x57U, 0x2BU, 0x7EU, 0x2EU, 0x32U, 0x8CU, 0x8AU, 0x33U
};

// Dedicated per-account limit namespace hash (fixed, do not change)
static const uint8_t LIMIT_NS[32] = {
    0xA4U, 0x82U, 0xE1U, 0xA5U, 0xB7U, 0xA9U, 0x05U, 0xA6U,
    0xF0U, 0xBEU, 0x7CU, 0xDCU, 0x83U, 0x7FU, 0x0FU, 0xE6U,
    0x92U, 0x5DU, 0x63U, 0x24U, 0xF9U, 0x8EU, 0xFBU, 0xAEU,
    0x2DU, 0x1AU, 0xF9U, 0xA2U, 0x4DU, 0xAAU, 0x41U, 0xABU
};

// Dedicated global totals namespace hash (fixed, do not change)
static const uint8_t TOTAL_NS[32] = {
    0x84U, 0xECU, 0xBEU, 0x4AU, 0xDCU, 0x84U, 0x76U, 0x79U,
    0xC0U, 0x5BU, 0x0EU, 0xBBU, 0xCAU, 0x34U, 0x7BU, 0xC8U,
    0x4DU, 0x44U, 0xAEU, 0xB5U, 0x6BU, 0x2DU, 0x25U, 0x2CU,
    0x84U, 0x93U, 0x0EU, 0xCBU, 0x11U, 0xC6U, 0xBCU, 0xCDU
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
        accept(SBUF("URIToken Voucher Create: Non-Remit transaction ignored."), __LINE__);

    uint8_t hook_acc[20];
    hook_account(SBUF(hook_acc));

    uint8_t otx_acc[20];
    otxn_field(SBUF(otx_acc), sfAccount);

    if (BUFFER_EQUAL_20(hook_acc, otx_acc))
        accept(SBUF("URIToken Voucher Create: Outgoing Remit accepted."), __LINE__);

    // Ignore Remits where hook_acc is only informed and not the destination
    uint8_t dst_acc[20];
    if (otxn_field(SBUF(dst_acc), sfDestination) != 20 || !BUFFER_EQUAL_20(dst_acc, hook_acc))
        accept(SBUF("URIToken Voucher Create: Not destination, ignoring."), __LINE__);

    // Load configuration
    uint8_t cfg_buf[10];
    if (state_foreign(SBUF(cfg_buf), (uint32_t)KEY_LIMIT, 32, (uint32_t)CONFIG_NS, 32, SBUF(hook_acc)) != 10)
        rollback(SBUF("URIToken Voucher Create: Configuration not set."), __LINE__);

    uint64_t cap = UINT64_FROM_BUF(cfg_buf);
    uint8_t crt = cfg_buf[8];
    if (crt != 1U)
        rollback(SBUF("URIToken Voucher Create: Voucher creation is paused."), __LINE__);

    // Reject unsupported flags (allow 0 or tfFullyCanonicalSig)
    uint8_t flags_buf[4];
    if (otxn_field(SBUF(flags_buf), sfFlags) == 4) {
        uint32_t flags = UINT32_FROM_BUF(flags_buf);
        if ((flags & ~0x80000000U) != 0U)
            rollback(SBUF("URIToken Voucher Create: Transaction flags are not supported."), __LINE__);
    }

    // Reject XAH/IOU amounts and inline minting
    if (otxn_slot(1) < 0)
        rollback(SBUF("URIToken Voucher Create: Could not load transaction slot."), __LINE__);

    if (slot_subfield(1, sfAmounts, 2) >= 0)
        rollback(SBUF("URIToken Voucher Create: Only URITokens are accepted, no XAH or IOUs."), __LINE__);

    if (slot_subfield(1, sfMintURIToken, 2) >= 0)
        rollback(SBUF("URIToken Voucher Create: Minting inside voucher create is not allowed."), __LINE__);

    // Extract exactly one 32-byte URITokenID (1-byte VL prefix 0x20 + 32 bytes)
    uint8_t uri_vl[34];
    if (otxn_field(SBUF(uri_vl), sfURITokenIDs) != 33 || uri_vl[0] != 32U)
        rollback(SBUF("URIToken Voucher Create: Send exactly one URIToken per voucher."), __LINE__);

    uint8_t *uritoken_id = uri_vl + 1;

    // Optional DEST parameter: 20-byte account ID allowed to claim
    // Absent means open claim, stored as 20 zero bytes
    uint8_t p_dest[4] = { 0x44U, 0x45U, 0x53U, 0x54U }; // DEST
    uint8_t allowed_dest[21];
    for (int i = 0; GUARD(22), i < 21; ++i)
        allowed_dest[i] = 0U;

    int64_t dlen = otxn_param(SBUF(allowed_dest), SBUF(p_dest));
    if (dlen != DOESNT_EXIST) {
        if (dlen != 20)
            rollback(SBUF("URIToken Voucher Create: DEST must be a 20-byte account ID."), __LINE__);

        if (BUFFER_EQUAL_20(allowed_dest, hook_acc))
            rollback(SBUF("URIToken Voucher Create: DEST cannot be the hook account."), __LINE__);

        uint8_t dest_or = 0U;
        for (int i = 0; GUARD(21), i < 20; ++i)
            dest_or |= allowed_dest[i];
        if (dest_or == 0U)
            rollback(SBUF("URIToken Voucher Create: DEST cannot be all zeros."), __LINE__);
    }

    // Prevent overwriting an active (20B) or pending (21B) voucher
    uint8_t existing[21];
    if (state(SBUF(existing), (uint32_t)uritoken_id, 32) != DOESNT_EXIST)
        rollback(SBUF("URIToken Voucher Create: Voucher already exists."), __LINE__);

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
            rollback(SBUF("URIToken Voucher Create: Creator voucher limit reached."), __LINE__);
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
        rollback(SBUF("URIToken Voucher Create: Failed to update creator limit."), __LINE__);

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
        rollback(SBUF("URIToken Voucher Create: Failed to update global totals."), __LINE__);

    // Store 20-byte allowed claim account under the URITokenID in default namespace
    if (state_set((uint32_t)allowed_dest, 20, (uint32_t)uritoken_id, 32) != 20)
        rollback(SBUF("URIToken Voucher Create: Failed to store voucher."), __LINE__);

    accept(SBUF("URIToken Voucher Create: Voucher created."), __LINE__);
    return 0;
}
