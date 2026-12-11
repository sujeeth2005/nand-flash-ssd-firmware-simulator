// Raw-flash API given to the storage code under test (C-callable).
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define FL_NUM_BLOCKS 4
#define FL_PAGES_PER_BLOCK 16
#define FL_PAGE_SIZE 32
#define FL_OK 0
#define FL_ERR_UNCORRECTABLE (-1)  /* torn / unreadable page */
#define FL_ERR_NOT_ERASED (-2)
#define FL_ERR_OUT_OF_ORDER (-3)
#define FL_ERR_OTHER (-4)
#define FL_ERR_POWER (-9)
int fl_read(uint32_t page, uint8_t* buf);          /* erased pages read as 0xFF */
int fl_program(uint32_t page, const uint8_t* buf); /* page must be erased; in-order within a block */
int fl_erase(uint32_t block);
#ifdef __cplusplus
}
#endif

#define KV_NUM_KEYS 6
typedef struct {
    const char* name;
    int (*mount)(void);                       /* called at every boot; RAM state must be rebuilt here */
    int (*put)(uint8_t key, uint32_t value);  /* 0 = acknowledged durable */
    int (*get)(uint8_t key, uint32_t* value); /* 0 = found, 1 = not found */
} KvOps;

/* Implementations registered with the harness. */
#ifdef __cplusplus
extern "C" {
#endif
extern const KvOps KV_NAIVE;
extern const KvOps KV_LOG_SAFE;
extern const KvOps KV_LOG_BUGGY;
#ifdef __cplusplus
}
#endif
