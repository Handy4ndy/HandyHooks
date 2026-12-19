//**************************************************************
// URI Token Voucher Claim Hook (UVC) - Xahau HandyHook Collection
// Author: @Handy_4ndy
// Credit: Voucher logic by Satish (technotip), https://github.com/technotip/Voucher
// Claim Blob: Wietse Wind, https://gist.github.com/WietseWind/5c3dfe291dd23bf2ca65edc39216dd42
// Claims a locked URIToken via 117B signed Blob Invoke, plus admin config & cbak.
//**************************************************************
//**************************************************************
#include "hookapi.h"

#ifndef ttINVOKE
#define ttINVOKE 99
#endif

#define WINDOW_LEDGERS 500000U
#define LSF_REQUIRE_DEST_TAG 0x00020000U
#define LSF_DISALLOW_INCOMING_REMIT 0x80000000U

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

static const uint8_t TEMP_NS[32] = {
    0x1CU, 0x6FU, 0x93U, 0x24U, 0x78U, 0x4AU, 0xC5U, 0x39U,
    0x45U, 0xB3U, 0xE3U, 0x42U, 0x8AU, 0x02U, 0x94U, 0xF9U,
    0x5AU, 0x3BU, 0x50U, 0x10U, 0x88U, 0x73U, 0x22U, 0x50U,
    0xDBU, 0xC8U, 0x51U, 0x77U, 0xF0U, 0x3BU, 0x0DU, 0x4FU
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
/* 22,  91: destination (dest_acc) */ 0x83U, 0x14U, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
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

    // Temp recovery record in TEMP_NS: voucher_key[32] || uritoken_id[32] || dest_acc[20]
    uint8_t temp_buf[84];
    if (state_foreign(SBUF(temp_buf), SBUF(txn_id), (uint32_t)TEMP_NS, 32, SBUF(hook_acc)) == 84) {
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
            // Overwrite pending sentinel in-place back to active 32-byte URITokenID
            state_set((uint32_t)(temp_buf + 32), 32, (uint32_t)(temp_buf + 0), 32);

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

            // Roll back destination total_claimed only (keep window_claimed charged against CAP)
            uint8_t acc_key[32];
            for (int i = 0; GUARD(21), i < 20; ++i)
                acc_key[i] = temp_buf[64 + i];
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

    accept(SBUF("URI Voucher Claim: Callback complete."), __LINE__);
    return 0;
}

int64_t hook(uint32_t reserved) {
    _g(1, 1);

    if (otxn_type() != ttINVOKE)
        accept(SBUF("URI Voucher Claim: Non-Invoke transaction ignored."), __LINE__);

    uint8_t hook_acc[20];
    hook_account(SBUF(hook_acc));

    uint8_t otx_acc[20];
    otxn_field(SBUF(otx_acc), sfAccount);

    // Ignore outgoing Invokes from hook_acc to third-party destinations
    uint8_t dst_acc[20];
    int64_t dst_len = otxn_field(SBUF(dst_acc), sfDestination);
    if (dst_len == 20 && !BUFFER_EQUAL_20(dst_acc, hook_acc))
        accept(SBUF("URI Voucher Claim: Outgoing Invoke accepted."), __LINE__);
    if (dst_len != 20 && !BUFFER_EQUAL_20(otx_acc, hook_acc))
        accept(SBUF("URI Voucher Claim: Non-destination Invoke ignored."), __LINE__);

    // Read sfBlob (1-byte VL prefix 0x75 + 117-byte claim payload = 118 bytes)
    uint8_t blob_vl[118];
    int64_t blen = otxn_field(SBUF(blob_vl), sfBlob);

    if (blen != 118 || blob_vl[0] != 117U) {
        // Admin configuration path
        uint8_t p_admin[5] = { 0x41U, 0x44U, 0x4DU, 0x49U, 0x4EU }; // ADMIN
        uint8_t admin_acc[20];
        if (hook_param(SBUF(admin_acc), SBUF(p_admin)) != 20) {
            for (int i = 0; GUARD(21), i < 20; ++i)
                admin_acc[i] = hook_acc[i];
        }

        if (!BUFFER_EQUAL_20(otx_acc, admin_acc))
            rollback(SBUF("URI Voucher Claim: Invalid claim blob or unauthorized admin."), __LINE__);

        uint8_t p_cap[3] = { 0x43U, 0x41U, 0x50U }; // CAP
        uint8_t p_crt[3] = { 0x43U, 0x52U, 0x54U }; // CRT
        uint8_t p_clm[3] = { 0x43U, 0x4CU, 0x4DU }; // CLM

        uint8_t cfg_buf[10];
        if (otxn_param((uint32_t)cfg_buf, 8, SBUF(p_cap)) != 8)
            rollback(SBUF("URI Voucher Claim: Provide an 8-byte CAP parameter."), __LINE__);

        uint8_t crt = 0;
        if (otxn_param((uint32_t)&crt, 1, SBUF(p_crt)) != 1 || crt > 1U)
            rollback(SBUF("URI Voucher Claim: Provide CRT as 0 or 1."), __LINE__);

        uint8_t clm = 0;
        if (otxn_param((uint32_t)&clm, 1, SBUF(p_clm)) != 1 || clm > 1U)
            rollback(SBUF("URI Voucher Claim: Provide CLM as 0 or 1."), __LINE__);

        cfg_buf[8] = crt;
        cfg_buf[9] = clm;

        if (state_foreign_set(SBUF(cfg_buf), (uint32_t)KEY_LIMIT, 32, (uint32_t)CONFIG_NS, 32, SBUF(hook_acc)) != 10)
            rollback(SBUF("URI Voucher Claim: Failed to save configuration."), __LINE__);

        // Initialize global TOTAL counters on first config if missing
        uint8_t total_buf[16];
        if (state_foreign(SBUF(total_buf), (uint32_t)KEY_TOTAL, 32, (uint32_t)TOTAL_NS, 32, SBUF(hook_acc)) != 16) {
            UINT64_TO_BUF(total_buf + 0, 0U);
            UINT64_TO_BUF(total_buf + 8, 0U);
            if (state_foreign_set(SBUF(total_buf), (uint32_t)KEY_TOTAL, 32, (uint32_t)TOTAL_NS, 32, SBUF(hook_acc)) != 16)
                rollback(SBUF("URI Voucher Claim: Failed to initialize global totals."), __LINE__);
        }

        accept(SBUF("URI Voucher Claim: Configuration updated."), __LINE__);
    }

    // Claim path: blob = sig[64] || pubkey[33] || dest_acc[20]
    uint8_t *blob = blob_vl + 1;
    uint8_t *sig = blob + 0;
    uint8_t *pubkey = blob + 64;
    uint8_t *voucher_key = blob + 65;
    uint8_t *dest_acc = blob + 97;

    // Load configuration
    uint8_t cfg_buf[10];
    if (state_foreign(SBUF(cfg_buf), (uint32_t)KEY_LIMIT, 32, (uint32_t)CONFIG_NS, 32, SBUF(hook_acc)) != 10)
        rollback(SBUF("URI Voucher Claim: Configuration not set."), __LINE__);

    uint64_t cap = UINT64_FROM_BUF(cfg_buf);
    uint8_t clm = cfg_buf[9];
    if (clm != 1U)
        rollback(SBUF("URI Voucher Claim: Voucher claiming is paused."), __LINE__);

    if (BUFFER_EQUAL_20(dest_acc, hook_acc))
        rollback(SBUF("URI Voucher Claim: Destination cannot be the hook account."), __LINE__);

    // Require Ed25519 (0xED) non-zero voucher public key
    if (pubkey[0] != 0xEDU)
        rollback(SBUF("URI Voucher Claim: Voucher public key must be Ed25519 (0xED)."), __LINE__);

    uint8_t key_or = 0U;
    for (int i = 0; GUARD(33), i < 32; ++i)
        key_or |= voucher_key[i];
    if (key_or == 0U)
        rollback(SBUF("URI Voucher Claim: Voucher public key cannot be all zeros."), __LINE__);

    // Verify voucher signature over pubkey[33] || dest_acc[20]
    if (util_verify((uint32_t)pubkey, 53, (uint32_t)sig, 64, (uint32_t)pubkey, 33) != 1)
        rollback(SBUF("URI Voucher Claim: Invalid voucher signature."), __LINE__);

    // Verify destination account exists and can receive a Remit without a destination tag
    uint8_t acc_kl[34];
    if (util_keylet(SBUF(acc_kl), KEYLET_ACCOUNT, (uint32_t)dest_acc, 20, 0, 0, 0, 0) != 34)
        rollback(SBUF("URI Voucher Claim: Failed to compute destination keylet."), __LINE__);

    if (slot_set(SBUF(acc_kl), 1) != 1)
        rollback(SBUF("URI Voucher Claim: Destination account does not exist."), __LINE__);

    if (slot_subfield(1, sfFlags, 2) == 2) {
        uint8_t dflags_buf[4];
        if (slot(SBUF(dflags_buf), 2) == 4) {
            uint32_t dflags = UINT32_FROM_BUF(dflags_buf);
            if ((dflags & LSF_REQUIRE_DEST_TAG) != 0U)
                rollback(SBUF("URI Voucher Claim: Destination requires a destination tag."), __LINE__);
            if ((dflags & LSF_DISALLOW_INCOMING_REMIT) != 0U)
                rollback(SBUF("URI Voucher Claim: Destination disallows incoming Remit."), __LINE__);
        }
    }

    // Look up locked URITokenID (32B = active, 33B = pending emit)
    uint8_t voucher_buf[33];
    int64_t vlen = state(SBUF(voucher_buf), (uint32_t)voucher_key, 32);
    if (vlen == 33)
        rollback(SBUF("URI Voucher Claim: Voucher claim already pending."), __LINE__);
    if (vlen != 32)
        rollback(SBUF("URI Voucher Claim: Voucher not found or already claimed."), __LINE__);

    // Check and update destination rolling limit
    uint32_t cur_ledger = (uint32_t)ledger_seq();
    uint8_t acc_key[32];
    for (int i = 0; GUARD(21), i < 20; ++i)
        acc_key[i] = dest_acc[i];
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
            rollback(SBUF("URI Voucher Claim: Destination claim limit reached."), __LINE__);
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
        rollback(SBUF("URI Voucher Claim: Failed to update destination limit."), __LINE__);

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
        rollback(SBUF("URI Voucher Claim: Failed to update global totals."), __LINE__);

    // Build and emit Remit transferring the URIToken to dest_acc
    etxn_reserve(1);

    uint32_t fls = cur_ledger + 1U;
    uint32_t lls = fls + 4U;
    UINT32_TO_BUF(FLS_OUT, fls);
    UINT32_TO_BUF(LLS_OUT, lls);
    for (int i = 0; GUARD(21), i < 20; ++i) {
        SRC_OUT[i] = hook_acc[i];
        DST_OUT[i] = dest_acc[i];
    }

    int64_t det_len = etxn_details((uint32_t)EMIT_OUT, 138U);
    if (det_len < 0)
        rollback(SBUF("URI Voucher Claim: Failed to build emit details."), __LINE__);

    // Append sfURITokenIDs (type 19, field 99): 0x00 0x13 0x63, VL 0x20, 32-byte ID
    uint8_t *uri_out = EMIT_OUT + det_len;
    uri_out[0] = 0x00U;
    uri_out[1] = 0x13U;
    uri_out[2] = 0x63U;
    uri_out[3] = 0x20U;
    for (int i = 0; GUARD(33), i < 32; ++i)
        uri_out[4 + i] = voucher_buf[i];

    uint32_t txn_len = 113U + (uint32_t)det_len + 36U;

    int64_t fee = etxn_fee_base((uint32_t)txn, txn_len);
    if (fee < 0)
        rollback(SBUF("URI Voucher Claim: Failed to calculate emit fee."), __LINE__);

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
        rollback(SBUF("URI Voucher Claim: Failed to emit URIToken Remit."), __LINE__);

    // Mark voucher pending in-place (33-byte sentinel: 0x01 || uritoken_id)
    uint8_t pending_buf[33];
    pending_buf[0] = 0x01U;
    for (int i = 0; GUARD(33), i < 32; ++i)
        pending_buf[1 + i] = voucher_buf[i];
    if (state_set(SBUF(pending_buf), (uint32_t)voucher_key, 32) != 33)
        rollback(SBUF("URI Voucher Claim: Failed to mark voucher pending."), __LINE__);

    // Store temp recovery record in dedicated TEMP_NS for cbak
    uint8_t temp_buf[84];
    for (int i = 0; GUARD(33), i < 32; ++i) {
        temp_buf[i] = voucher_key[i];
        temp_buf[32 + i] = voucher_buf[i];
    }
    for (int i = 0; GUARD(21), i < 20; ++i)
        temp_buf[64 + i] = dest_acc[i];
    if (state_foreign_set(SBUF(temp_buf), SBUF(emithash), (uint32_t)TEMP_NS, 32, SBUF(hook_acc)) != 84)
        rollback(SBUF("URI Voucher Claim: Failed to store callback recovery state."), __LINE__);

    accept(SBUF("URI Voucher Claim: Voucher claimed and URIToken emitted."), __LINE__);
    return 0;
}
