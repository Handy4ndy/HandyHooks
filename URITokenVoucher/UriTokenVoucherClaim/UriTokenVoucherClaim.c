//**************************************************************
// Xahau Hook: URIToken Voucher Claim + Admin Config + Callback
// Author: @Handy_4ndy
//
// Original Xahau voucher logic by Satish (technotip):
// https://github.com/technotip/Voucher
//
// Claims a locked URIToken voucher with an Invoke from the claim
// account carrying HookParameter ID (the 32-byte URITokenID).
// The URIToken is emitted to the Invoke sender. Without ID, an
// admin Invoke updates the CAP/CRT/CLM configuration.
//**************************************************************
#include "hookapi.h"

#ifndef ttINVOKE
#define ttINVOKE 99
#endif

#define WINDOW_LEDGERS 500000U
#define LSF_REQUIRE_DEST_TAG 0x00020000U
#define LSF_DISALLOW_INCOMING_REMIT 0x80000000U
#define LSF_DEPOSIT_AUTH 0x01000000U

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

// Dedicated callback temp namespace hash (fixed, do not change)
static const uint8_t TEMP_NS[32] = {
    0xB1U, 0x5DU, 0x6DU, 0xF1U, 0x84U, 0x58U, 0xF7U, 0xEFU,
    0x88U, 0x1AU, 0xFDU, 0xB0U, 0x7DU, 0x6BU, 0x7BU, 0x9BU,
    0x73U, 0xB3U, 0x9BU, 0x32U, 0xF0U, 0x6CU, 0x55U, 0xFBU,
    0x2AU, 0xA4U, 0xC7U, 0xE7U, 0xD8U, 0xB1U, 0x43U, 0xC8U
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

// Remit tx skeleton (header fields up to byte 113, followed by EmitDetails and sfURITokenIDs)
static uint8_t txn[300] = {
/*  3,   0: tt = Remit (0x005F)    */ 0x12U, 0x00U, 0x5FU,
/*  5,   3: flags (tfCanonicalSig) */ 0x22U, 0x80U, 0x00U, 0x00U, 0x00U,
/*  5,   8: sequence = 0           */ 0x24U, 0x00U, 0x00U, 0x00U, 0x00U,
/*  6,  13: firstLedgerSequence    */ 0x20U, 0x1AU, 0, 0, 0, 0,
/*  6,  19: lastLedgerSequence     */ 0x20U, 0x1BU, 0, 0, 0, 0,
/*  9,  25: fee                    */ 0x68U, 0x40U, 0, 0, 0, 0, 0, 0, 0,
/* 35,  34: signingPubKey (zeros)  */ 0x73U, 0x21U, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
/* 22,  69: account (hook_acc)     */ 0x81U, 0x14U, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
/* 22,  91: destination (otx_acc)  */ 0x83U, 0x14U, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
/* 113+: emit details (up to 138B) + sfURITokenIDs (36B) = max 287B */
};

#define FLS_OUT  (txn + 15U)
#define LLS_OUT  (txn + 21U)
#define FEE_OUT  (txn + 26U)
#define SRC_OUT  (txn + 71U)
#define DST_OUT  (txn + 93U)
#define EMIT_OUT (txn + 113U)

int64_t cbak(uint32_t reserved) {
    _g(1, 1);

    uint8_t hook_acc[20];
    hook_account(SBUF(hook_acc));

    uint8_t txn_id[32];
    otxn_id(SBUF(txn_id), 0);

    // Temp recovery record in TEMP_NS: uritoken_id[32] || allowed_dest[20] || claimer_acc[20]
    uint8_t temp_buf[72];
    if (state_foreign(SBUF(temp_buf), SBUF(txn_id), (uint32_t)TEMP_NS, 32, SBUF(hook_acc)) == 72) {
        // Delete temp recovery state first to free reserve headroom immediately
        state_foreign_set(0, 0, SBUF(txn_id), (uint32_t)TEMP_NS, 32, SBUF(hook_acc));

        int failed = (reserved != 0U) ? 1 : 0;
        if (!failed) {
            int64_t mslot = meta_slot(0);
            if (mslot >= 0 && slot_subfield(mslot, sfTransactionResult, 1) >= 0) {
                uint8_t res_code = 0;
                if (slot((uint32_t)&res_code, 1, 1) == 1 && res_code != 0U)
                    failed = 1;
            }
        }

        if (failed) {
            // Overwrite pending sentinel in-place back to active 20-byte allowed_dest
            state_set((uint32_t)(temp_buf + 32), 20, (uint32_t)(temp_buf + 0), 32);

            // Roll back global claimed count
            uint8_t total_buf[16];
            if (state_foreign(SBUF(total_buf), (uint32_t)KEY_TOTAL, 32, (uint32_t)TOTAL_NS, 32, SBUF(hook_acc)) == 16) {
                uint64_t g_created = UINT64_FROM_BUF(total_buf + 0);
                uint64_t g_claimed = UINT64_FROM_BUF(total_buf + 8);
                if (g_claimed > 0U)
                    g_claimed -= 1U;
                UINT64_TO_BUF(total_buf + 0, g_created);
                UINT64_TO_BUF(total_buf + 8, g_claimed);
                state_foreign_set(SBUF(total_buf), (uint32_t)KEY_TOTAL, 32, (uint32_t)TOTAL_NS, 32, SBUF(hook_acc));
            }

            // Roll back claimer total_claimed only (keep window_claimed charged against CAP)
            uint8_t acc_key[32];
            for (int i = 0; GUARD(21), i < 20; ++i)
                acc_key[i] = temp_buf[52 + i];
            for (int i = 20; GUARD(13), i < 32; ++i)
                acc_key[i] = 0U;

            uint8_t lim_buf[40];
            if (state_foreign(SBUF(lim_buf), SBUF(acc_key), (uint32_t)LIMIT_NS, 32, SBUF(hook_acc)) == 40) {
                uint64_t total_claimed = UINT64_FROM_BUF(lim_buf + 8);
                if (total_claimed > 0U)
                    total_claimed -= 1U;
                UINT64_TO_BUF(lim_buf + 8, total_claimed);
                state_foreign_set(SBUF(lim_buf), SBUF(acc_key), (uint32_t)LIMIT_NS, 32, SBUF(hook_acc));
            }
        } else {
            // Emit succeeded: remove pending voucher entry
            state_set(0, 0, (uint32_t)(temp_buf + 0), 32);
        }
    }

    accept(SBUF("URIToken Voucher Claim: Callback complete."), __LINE__);
    return 0;
}

int64_t hook(uint32_t reserved) {
    _g(1, 1);

    if (otxn_type() != ttINVOKE)
        accept(SBUF("URIToken Voucher Claim: Non-Invoke transaction ignored."), __LINE__);

    uint8_t hook_acc[20];
    hook_account(SBUF(hook_acc));

    uint8_t otx_acc[20];
    otxn_field(SBUF(otx_acc), sfAccount);

    // Ignore outgoing Invokes from hook_acc to third-party destinations
    uint8_t dst_acc[20];
    int64_t dst_len = otxn_field(SBUF(dst_acc), sfDestination);
    if (dst_len == 20 && !BUFFER_EQUAL_20(dst_acc, hook_acc))
        accept(SBUF("URIToken Voucher Claim: Outgoing Invoke accepted."), __LINE__);

    // Read HookParameter ID (32-byte URITokenID)
    uint8_t p_id[2] = { 0x49U, 0x44U }; // ID
    uint8_t uritoken_id[33];
    int64_t id_len = otxn_param(SBUF(uritoken_id), SBUF(p_id));

    if (id_len == DOESNT_EXIST) {
        // Admin configuration path
        uint8_t p_admin[5] = { 0x41U, 0x44U, 0x4DU, 0x49U, 0x4EU }; // ADMIN
        uint8_t admin_acc[20];
        if (hook_param(SBUF(admin_acc), SBUF(p_admin)) != 20) {
            for (int i = 0; GUARD(21), i < 20; ++i)
                admin_acc[i] = hook_acc[i];
        }

        if (!BUFFER_EQUAL_20(otx_acc, admin_acc))
            rollback(SBUF("URIToken Voucher Claim: Missing ID parameter or unauthorized admin."), __LINE__);

        uint8_t p_cap[3] = { 0x43U, 0x41U, 0x50U }; // CAP
        uint8_t p_crt[3] = { 0x43U, 0x52U, 0x54U }; // CRT
        uint8_t p_clm[3] = { 0x43U, 0x4CU, 0x4DU }; // CLM

        uint8_t cfg_buf[10];
        if (otxn_param((uint32_t)cfg_buf, 8, SBUF(p_cap)) != 8)
            rollback(SBUF("URIToken Voucher Claim: Provide an 8-byte CAP parameter."), __LINE__);

        uint8_t crt = 0;
        if (otxn_param((uint32_t)&crt, 1, SBUF(p_crt)) != 1 || crt > 1U)
            rollback(SBUF("URIToken Voucher Claim: Provide CRT as 0 or 1."), __LINE__);

        uint8_t clm = 0;
        if (otxn_param((uint32_t)&clm, 1, SBUF(p_clm)) != 1 || clm > 1U)
            rollback(SBUF("URIToken Voucher Claim: Provide CLM as 0 or 1."), __LINE__);

        cfg_buf[8] = crt;
        cfg_buf[9] = clm;

        if (state_foreign_set(SBUF(cfg_buf), (uint32_t)KEY_LIMIT, 32, (uint32_t)CONFIG_NS, 32, SBUF(hook_acc)) != 10)
            rollback(SBUF("URIToken Voucher Claim: Failed to save configuration."), __LINE__);

        // Initialize global TOTAL counters on first config if missing
        uint8_t total_buf[16];
        if (state_foreign(SBUF(total_buf), (uint32_t)KEY_TOTAL, 32, (uint32_t)TOTAL_NS, 32, SBUF(hook_acc)) != 16) {
            UINT64_TO_BUF(total_buf + 0, 0U);
            UINT64_TO_BUF(total_buf + 8, 0U);
            if (state_foreign_set(SBUF(total_buf), (uint32_t)KEY_TOTAL, 32, (uint32_t)TOTAL_NS, 32, SBUF(hook_acc)) != 16)
                rollback(SBUF("URIToken Voucher Claim: Failed to initialize global totals."), __LINE__);
        }

        accept(SBUF("URIToken Voucher Claim: Configuration updated."), __LINE__);
    }

    // Claim path
    if (id_len != 32)
        rollback(SBUF("URIToken Voucher Claim: ID must be a 32-byte URIToken ID."), __LINE__);

    if (dst_len != 20 || !BUFFER_EQUAL_20(dst_acc, hook_acc))
        rollback(SBUF("URIToken Voucher Claim: Invoke destination must be the hook account."), __LINE__);

    if (BUFFER_EQUAL_20(otx_acc, hook_acc))
        rollback(SBUF("URIToken Voucher Claim: Hook account cannot claim vouchers."), __LINE__);

    // Load configuration
    uint8_t cfg_buf[10];
    if (state_foreign(SBUF(cfg_buf), (uint32_t)KEY_LIMIT, 32, (uint32_t)CONFIG_NS, 32, SBUF(hook_acc)) != 10)
        rollback(SBUF("URIToken Voucher Claim: Configuration not set."), __LINE__);

    uint64_t cap = UINT64_FROM_BUF(cfg_buf);
    uint8_t clm = cfg_buf[9];
    if (clm != 1U)
        rollback(SBUF("URIToken Voucher Claim: Voucher claiming is paused."), __LINE__);

    // Look up voucher (20B = active allowed_dest, 21B = pending emit)
    uint8_t vbuf[21];
    int64_t vlen = state(SBUF(vbuf), (uint32_t)uritoken_id, 32);
    if (vlen == 21)
        rollback(SBUF("URIToken Voucher Claim: Voucher claim already pending."), __LINE__);
    if (vlen != 20)
        rollback(SBUF("URIToken Voucher Claim: Voucher not found or already claimed."), __LINE__);

    // Restricted voucher: only the stored claim account may claim
    uint8_t dest_or = 0U;
    for (int i = 0; GUARD(21), i < 20; ++i)
        dest_or |= vbuf[i];
    if (dest_or != 0U && !BUFFER_EQUAL_20(otx_acc, vbuf))
        rollback(SBUF("URIToken Voucher Claim: Caller is not authorized to claim this voucher."), __LINE__);

    // Verify claimer account exists and can receive a Remit without a destination tag
    uint8_t acc_kl[34];
    if (util_keylet(SBUF(acc_kl), KEYLET_ACCOUNT, (uint32_t)otx_acc, 20, 0, 0, 0, 0) != 34)
        rollback(SBUF("URIToken Voucher Claim: Failed to compute claimer keylet."), __LINE__);

    if (slot_set(SBUF(acc_kl), 1) != 1)
        rollback(SBUF("URIToken Voucher Claim: Claimer account does not exist."), __LINE__);

    if (slot_subfield(1, sfFlags, 2) == 2) {
        uint8_t dflags_buf[4];
        if (slot(SBUF(dflags_buf), 2) == 4) {
            uint32_t dflags = UINT32_FROM_BUF(dflags_buf);
            if ((dflags & LSF_REQUIRE_DEST_TAG) != 0U)
                rollback(SBUF("URIToken Voucher Claim: Claimer requires a destination tag."), __LINE__);
            if ((dflags & LSF_DISALLOW_INCOMING_REMIT) != 0U)
                rollback(SBUF("URIToken Voucher Claim: Claimer disallows incoming Remit."), __LINE__);
            if ((dflags & LSF_DEPOSIT_AUTH) != 0U)
                rollback(SBUF("URIToken Voucher Claim: Claimer has DepositAuth enabled."), __LINE__);
        }
    }

    // Check and update claimer rolling limit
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

    if (ledger_claim != 0U && cur_ledger >= ledger_claim && (cur_ledger - ledger_claim) <= WINDOW_LEDGERS) {
        if (cap > 0U && window_claimed >= cap)
            rollback(SBUF("URIToken Voucher Claim: Claimer claim limit reached."), __LINE__);
        window_claimed += 1U;
    } else {
        window_claimed = 1U;
        ledger_claim = cur_ledger;
    }
    total_claimed += 1U;

    UINT64_TO_BUF(lim_buf + 0,  total_created);
    UINT64_TO_BUF(lim_buf + 8,  total_claimed);
    UINT64_TO_BUF(lim_buf + 16, window_created);
    UINT64_TO_BUF(lim_buf + 24, window_claimed);
    UINT32_TO_BUF(lim_buf + 32, ledger_create);
    UINT32_TO_BUF(lim_buf + 36, ledger_claim);

    if (state_foreign_set(SBUF(lim_buf), SBUF(acc_key), (uint32_t)LIMIT_NS, 32, SBUF(hook_acc)) != 40)
        rollback(SBUF("URIToken Voucher Claim: Failed to update claimer limit."), __LINE__);

    // Increment global claimed counter
    uint8_t total_buf[16];
    uint64_t g_created = 0;
    uint64_t g_claimed = 0;
    if (state_foreign(SBUF(total_buf), (uint32_t)KEY_TOTAL, 32, (uint32_t)TOTAL_NS, 32, SBUF(hook_acc)) == 16) {
        g_created = UINT64_FROM_BUF(total_buf + 0);
        g_claimed = UINT64_FROM_BUF(total_buf + 8);
    }
    g_claimed += 1U;
    UINT64_TO_BUF(total_buf + 0, g_created);
    UINT64_TO_BUF(total_buf + 8, g_claimed);
    if (state_foreign_set(SBUF(total_buf), (uint32_t)KEY_TOTAL, 32, (uint32_t)TOTAL_NS, 32, SBUF(hook_acc)) != 16)
        rollback(SBUF("URIToken Voucher Claim: Failed to update global totals."), __LINE__);

    // Build and emit Remit transferring the URIToken to the claimer (otx_acc)
    etxn_reserve(1);

    uint32_t fls = cur_ledger + 1U;
    uint32_t lls = fls + 4U;
    UINT32_TO_BUF(FLS_OUT, fls);
    UINT32_TO_BUF(LLS_OUT, lls);
    for (int i = 0; GUARD(21), i < 20; ++i) {
        SRC_OUT[i] = hook_acc[i];
        DST_OUT[i] = otx_acc[i];
    }

    int64_t det_len = etxn_details((uint32_t)EMIT_OUT, 138U);
    if (det_len < 0)
        rollback(SBUF("URIToken Voucher Claim: Failed to build emit details."), __LINE__);

    // Append sfURITokenIDs (type 19, field 99): 0x00 0x13 0x63, VL 0x20, 32-byte ID
    uint8_t *uri_out = EMIT_OUT + det_len;
    uri_out[0] = 0x00U;
    uri_out[1] = 0x13U;
    uri_out[2] = 0x63U;
    uri_out[3] = 0x20U;
    for (int i = 0; GUARD(33), i < 32; ++i)
        uri_out[4 + i] = uritoken_id[i];

    uint32_t txn_len = 113U + (uint32_t)det_len + 36U;

    int64_t fee = etxn_fee_base((uint32_t)txn, txn_len);
    if (fee < 0)
        rollback(SBUF("URIToken Voucher Claim: Failed to calculate emit fee."), __LINE__);

    uint8_t *fb = FEE_OUT;
    *fb++ = 0x40U | ((uint8_t)((fee >> 56) & 0x3FU));
    *fb++ = (uint8_t)((fee >> 48) & 0xFFU);
    *fb++ = (uint8_t)((fee >> 40) & 0xFFU);
    *fb++ = (uint8_t)((fee >> 32) & 0xFFU);
    *fb++ = (uint8_t)((fee >> 24) & 0xFFU);
    *fb++ = (uint8_t)((fee >> 16) & 0xFFU);
    *fb++ = (uint8_t)((fee >> 8)  & 0xFFU);
    *fb++ = (uint8_t)(fee & 0xFFU);

    uint8_t emithash[32];
    if (emit(SBUF(emithash), (uint32_t)txn, txn_len) != 32)
        rollback(SBUF("URIToken Voucher Claim: Failed to emit URIToken Remit."), __LINE__);

    // Mark voucher pending in-place (21-byte sentinel: 0x01 || allowed_dest[20])
    uint8_t pending_buf[21];
    pending_buf[0] = 0x01U;
    for (int i = 0; GUARD(21), i < 20; ++i)
        pending_buf[1 + i] = vbuf[i];
    if (state_set(SBUF(pending_buf), (uint32_t)uritoken_id, 32) != 21)
        rollback(SBUF("URIToken Voucher Claim: Failed to mark voucher pending."), __LINE__);

    // Store temp recovery record in dedicated TEMP_NS for cbak
    uint8_t temp_buf[72];
    for (int i = 0; GUARD(33), i < 32; ++i)
        temp_buf[i] = uritoken_id[i];
    for (int i = 0; GUARD(21), i < 20; ++i) {
        temp_buf[32 + i] = vbuf[i];
        temp_buf[52 + i] = otx_acc[i];
    }
    if (state_foreign_set(SBUF(temp_buf), SBUF(emithash), (uint32_t)TEMP_NS, 32, SBUF(hook_acc)) != 72)
        rollback(SBUF("URIToken Voucher Claim: Failed to store callback recovery state."), __LINE__);

    accept(SBUF("URIToken Voucher Claim: Voucher claimed and URIToken emitted."), __LINE__);
    return 0;
}
