// Implementations B and C: append-only log over two blocks with copy-then-switch compaction.
// B (safe): finds the append point by scanning for the first erased page and finishes an
//           interrupted compaction at mount.
// C (subtle bug): assumes the append point = number of valid records, so a torn page at the
//           tail of the log is never skipped.
#include "flash_api.h"
#include <string.h>
#define PPB FL_PAGES_PER_BLOCK
typedef struct { uint8_t valid; uint32_t val, seq; uint8_t blk; } Ent;
static Ent tb[KV_NUM_KEYS]; static uint32_t next_seq; static uint8_t active; static uint32_t freep[2];
static int BUGGY;

static uint8_t crc(const uint8_t* b) { uint8_t c = 0x5A; for (int i = 0; i < 10; i++) c = (uint8_t)((c << 1 | c >> 7) ^ b[i]); return c; }
static void enc(uint8_t* b, uint8_t k, uint32_t v, uint32_t s) { memset(b, 0xFF, FL_PAGE_SIZE); b[0] = 0xA5; b[1] = k; memcpy(b + 2, &v, 4); memcpy(b + 6, &s, 4); b[10] = crc(b); }
static int wr(uint8_t blk, uint8_t k, uint32_t v, uint32_t s) { uint8_t b[FL_PAGE_SIZE]; enc(b, k, v, s); return fl_program(blk * PPB + freep[blk], b); }

static int l_mount(void) {
    memset(tb, 0, sizeof tb); next_seq = 1; active = 0; freep[0] = freep[1] = 0;
    uint32_t maxseq = 0, nvalid[2] = {0, 0}; int any = 0;
    for (uint8_t blk = 0; blk < 2; blk++) for (uint32_t p = 0; p < PPB; p++) {
        uint8_t b[FL_PAGE_SIZE]; int r = fl_read(blk * PPB + p, b);
        if (r == FL_ERR_POWER) return r;
        int erased = (r == FL_OK); if (erased) for (int i = 0; i < FL_PAGE_SIZE; i++) if (b[i] != 0xFF) { erased = 0; break; }
        if (!erased) freep[blk] = p + 1;                 // page is used (valid, torn or garbage)
        if (r != FL_OK || erased || b[0] != 0xA5 || b[10] != crc(b) || b[1] >= KV_NUM_KEYS) continue;
        uint32_t v, s; memcpy(&v, b + 2, 4); memcpy(&s, b + 6, 4); nvalid[blk]++; any = 1;
        if (!tb[b[1]].valid || s > tb[b[1]].seq) { tb[b[1]].valid = 1; tb[b[1]].val = v; tb[b[1]].seq = s; tb[b[1]].blk = blk; }
        if (s > maxseq) { maxseq = s; active = blk; }
    }
    next_seq = maxseq + 1;
    if (BUGGY) { freep[0] = nvalid[0]; freep[1] = nvalid[1]; return 0; }   // <-- the bug
    if (!any && freep[0] != 0) { int r = fl_erase(0); if (r) return r; freep[0] = 0; }
    for (int k = 0; k < KV_NUM_KEYS; k++)            // finish an interrupted compaction
        if (tb[k].valid && tb[k].blk != active) {
            if (freep[active] >= PPB) return FL_ERR_OTHER;
            int r = wr(active, (uint8_t)k, tb[k].val, next_seq);
            freep[active]++; if (r) return r;
            tb[k].seq = next_seq++; tb[k].blk = active;
        }
    return 0;
}
static int l_put(uint8_t key, uint32_t v) {
    if (freep[active] >= PPB) {                      // compaction: copy live data, then switch
        uint8_t t = (uint8_t)(1 - active); int r = fl_erase(t); if (r) return r; freep[t] = 0;
        for (int k = 0; k < KV_NUM_KEYS; k++) if (tb[k].valid) {
            r = wr(t, (uint8_t)k, tb[k].val, next_seq); freep[t]++; if (r) return r;
            tb[k].seq = next_seq++; tb[k].blk = t;
        }
        active = t;
    }
    int r = wr(active, key, v, next_seq); freep[active]++; if (r) return r;
    tb[key].valid = 1; tb[key].val = v; tb[key].seq = next_seq++; tb[key].blk = active; return 0;
}
static int l_get(uint8_t key, uint32_t* v) { if (!tb[key].valid) return 1; *v = tb[key].val; return 0; }
static int b_mount(void) { BUGGY = 0; return l_mount(); }
static int c_mount(void) { BUGGY = 1; return l_mount(); }
const KvOps KV_LOG_SAFE = {"B log + compaction (careful)", b_mount, l_put, l_get};
const KvOps KV_LOG_BUGGY = {"C log + compaction (torn-tail bug)", c_mount, l_put, l_get};
