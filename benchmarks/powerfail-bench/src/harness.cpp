// Generic power-cut harness: runs ANY KvOps implementation on nandsim's raw FlashModel
// (no FTL involved), cutting power at every flash mutation in each tear mode.
#include "flash_api.h"
#include "nandsim/flash_model.hpp"
#include <cstdio>
#include <map>
#include <string>
#include <vector>
using namespace nandsim;
static FlashModel* F;
extern "C" int fl_read(uint32_t page, uint8_t* buf) {
    std::vector<uint8_t> d; Oob o; Status s = F->read_page(page, &d, &o);
    if (s == Status::ErrPowerLoss) return FL_ERR_POWER;
    if (s == Status::ErrUncorrectable) return FL_ERR_UNCORRECTABLE;
    if (s != Status::Ok) return FL_ERR_OTHER;
    for (int i = 0; i < FL_PAGE_SIZE; i++) buf[i] = d[i];
    return FL_OK;
}
extern "C" int fl_program(uint32_t page, const uint8_t* buf) {
    Status s = F->program_page(page, buf, FL_PAGE_SIZE, Oob{});
    if (s == Status::Ok) return FL_OK;
    if (s == Status::ErrPowerLoss) return FL_ERR_POWER;
    if (s == Status::ErrNotErased) return FL_ERR_NOT_ERASED;
    if (s == Status::ErrOutOfOrder) return FL_ERR_OUT_OF_ORDER;
    return FL_ERR_OTHER;
}
extern "C" int fl_erase(uint32_t block) {
    Status s = F->erase_block(block);
    return s == Status::Ok ? FL_OK : s == Status::ErrPowerLoss ? FL_ERR_POWER : FL_ERR_OTHER;
}

struct Op { uint8_t key; uint32_t val; };
static std::vector<Op> workload(int n) {
    std::vector<Op> w; uint32_t x = 12345;
    for (int i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; w.push_back({uint8_t((x >> 16) % KV_NUM_KEYS), uint32_t(1000 + i)}); }
    return w;
}
// returns "" if every promise holds, else a failure category
static std::string verify(const KvOps& kv, std::map<int, uint32_t>& ref, int infl_key, uint32_t infl_val) {
    for (int k = 0; k < KV_NUM_KEYS; k++) {
        uint32_t v = 0; int r = kv.get((uint8_t)k, &v); bool had = ref.count(k);
        if (k == infl_key && r == 0 && v == infl_val) { ref[k] = v; continue; }   // in-flight write landed: fine
        if (had && r != 0) return "lost acknowledged data";
        if (had && v != ref[k]) return "wrong (stale or garbage) value";
        if (!had && r == 0) return "phantom value";
    }
    return "";
}
static std::string trial(const KvOps& kv, const std::vector<Op>& w, long cut, TearMode mode, uint64_t* muts) {
    FlashGeometry g{FL_NUM_BLOCKS, FL_PAGES_PER_BLOCK, FL_PAGE_SIZE}; FlashModel fm(g); F = &fm;
    std::map<int, uint32_t> ref;
    if (kv.mount() != 0) return "mount failed on blank flash";
    uint64_t base = fm.mutation_count();
    if (cut >= 0) fm.arm_power_loss((uint64_t)cut, mode);
    size_t i = 0;
    for (; i < w.size(); i++) {
        int r = kv.put(w[i].key, w[i].val);
        if (!fm.powered()) break;
        if (r != 0) return "write refused without a power cut";
        ref[w[i].key] = w[i].val;
    }
    if (cut < 0) { if (muts) *muts = fm.mutation_count() - base; }
    if (!fm.powered()) {
        fm.power_cycle();
        if (kv.mount() != 0) return "device does not boot after power cut";
        std::string f = verify(kv, ref, w[i].key, w[i].val); if (!f.empty()) return f + " right after recovery";
        for (i++; i < w.size(); i++) {                  // keep using the device after recovery
            if (kv.put(w[i].key, w[i].val) != 0) return "device cannot write after recovery";
            ref[w[i].key] = w[i].val;
        }
    }
    std::string f = verify(kv, ref, -1, 0); if (!f.empty()) return f + " at end of workload";
    fm.power_cycle(); if (kv.mount() != 0) return "device does not boot after clean restart";
    f = verify(kv, ref, -1, 0); if (!f.empty()) return f + " after clean restart";
    return "";
}
int main() {
    auto w = workload(60);
    const KvOps* impls[] = {&KV_NAIVE, &KV_LOG_SAFE, &KV_LOG_BUGGY};
    const TearMode modes[] = {TearMode::Lost, TearMode::Torn}; const char* mname[] = {"lost", "torn"};
    for (auto kv : impls) {
        uint64_t M = 0; std::string f0 = trial(*kv, w, -1, TearMode::Lost, &M);
        std::map<std::string, int> cats; long trials = 0, fails = 0; std::string first;
        for (uint64_t c = 0; c < M; c++) for (int m = 0; m < 2; m++) {
            std::string f = trial(*kv, w, (long)c, modes[m], nullptr); trials++;
            if (!f.empty()) { fails++; cats[f]++; if (first.empty()) first = "cut #" + std::to_string(c) + " (" + mname[m] + "): " + f; }
        }
        printf("\n%s\n  no-crash run: %s | flash mutations: %llu\n  power-cut trials: %ld | failed: %ld (%.1f%%)\n",
               kv->name, f0.empty() ? "pass" : f0.c_str(), (unsigned long long)M, trials, fails, trials ? 100.0 * fails / trials : 0.0);
        for (auto& c : cats) printf("    %4d x %s\n", c.second, c.first.c_str());
        if (!first.empty()) printf("  first failure: %s\n", first.c_str());
    }
    return 0;
}
