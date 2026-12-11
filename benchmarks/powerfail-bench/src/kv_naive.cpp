// Implementation A: "erase the block, then rewrite the whole table". Typical first attempt.
#include "flash_api.h"
#include <string.h>
static uint32_t tbl[KV_NUM_KEYS]; static uint8_t has[KV_NUM_KEYS];
static int a_mount(void) {
    uint8_t b[FL_PAGE_SIZE]; memset(tbl, 0, sizeof tbl); memset(has, 0, sizeof has);
    if (fl_read(0, b) != FL_OK) return 0;      // unreadable -> start empty
    if (b[0] != 0xA5) return 0;
    for (int k = 0; k < KV_NUM_KEYS; k++) { has[k] = b[1 + k * 5]; memcpy(&tbl[k], &b[2 + k * 5], 4); }
    return 0;
}
static int a_put(uint8_t key, uint32_t v) {
    uint8_t b[FL_PAGE_SIZE]; memset(b, 0xFF, sizeof b);
    uint32_t t[KV_NUM_KEYS]; uint8_t h[KV_NUM_KEYS]; memcpy(t, tbl, sizeof t); memcpy(h, has, sizeof h);
    t[key] = v; h[key] = 1; b[0] = 0xA5;
    for (int k = 0; k < KV_NUM_KEYS; k++) { b[1 + k * 5] = h[k]; memcpy(&b[2 + k * 5], &t[k], 4); }
    int r = fl_erase(0); if (r) return r;
    r = fl_program(0, b); if (r) return r;
    memcpy(tbl, t, sizeof t); memcpy(has, h, sizeof h); return 0;
}
static int a_get(uint8_t key, uint32_t* v) { if (!has[key]) return 1; *v = tbl[key]; return 0; }
const KvOps KV_NAIVE = {"A naive erase-then-rewrite", a_mount, a_put, a_get};
