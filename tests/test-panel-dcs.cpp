// B1L-0371: host check of B2LPanel.h -- closed list, payload packing, read parsing. Fake DSIM registers.
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cassert>
#include <vector>
typedef int wait_result_t; typedef void *thread_t; typedef int kern_return_t;
struct IOLock {}; struct IOMemoryMap { uint64_t getVirtualAddress() { return 0; } };
static void IOSleep(unsigned) {}
static void b2l_diag_record(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); }
static void IOLockLock(IOLock *) {} static void IOLockUnlock(IOLock *) {}
static bool PE_parse_boot_argn(const char *, void *, int) { return false; }
#define OSSafeReleaseNULL(x)
enum { kIODirectionInOut = 3, kIOMapInhibitCache = 0, KERN_SUCCESS = 0 };
struct IOMemoryDescriptor { static IOMemoryDescriptor *withPhysicalAddress(uint64_t, unsigned, int) { return nullptr; } IOMemoryMap *map(int) { return nullptr; } };
static IOLock the_lock;
static IOLock *IOLockAlloc() { return &the_lock; }
static void IOLockSleep(IOLock *, void *, int) {}
static void IOLockWakeup(IOLock *, void *, bool) {}
enum { THREAD_UNINT = 0 };
static kern_return_t kernel_thread_start(void (*)(void *, wait_result_t), void *, thread_t *) { return 1; }
static void thread_deallocate(thread_t) {}
static uint32_t regs[0x400];
#define B2L_PANEL_HOST_TEST 1
#include "../drivers/display/B2LPanel.h"

struct RegWrite { uint32_t off, v; };
static std::vector<RegWrite> writes;
static std::vector<uint32_t> rxq;
static bool simulate_reads;
static bool sim_ph_stuck;      /* header FIFO never reports empty (INTSRC bit28 never set) */
static bool sim_pl_stuck;      /* long-write payload FIFO never empties */
static uint32_t sim_aor;

extern "C" void b2l_panel_host_wr(uint32_t off, uint32_t v)
{
    writes.push_back({off, v});
    if (off == B2L_DSIM_INTSRC) { regs[off / 4] &= ~v; return; }   /* write 1 to clear */
    regs[off / 4] = v;
    if (off == B2L_DSIM_PAYLOAD) { regs[B2L_DSIM_FIFOCTRL / 4] &= ~(1u << 8); return; }
    if (off != B2L_DSIM_PKTHDR) return;
    uint32_t id = v & 0xff, reg = (v >> 8) & 0xff;
    if (sim_ph_stuck) return;   /* header FIFO never empties: no SFR_PH_FIFO_EMPTY event */
    if (id == 0x39 && !sim_pl_stuck) regs[B2L_DSIM_FIFOCTRL / 4] |= (1u << 8);
    regs[B2L_DSIM_FIFOCTRL / 4] |= (1u << 10);
    regs[B2L_DSIM_INTSRC / 4] |= (1u << 28);
    if (!simulate_reads || id != 0x06) return;
    rxq.clear();
    if (reg == 0x04) {
        rxq.push_back(0x00031c);       /* long read, 3 bytes */
        rxq.push_back(0x00332211);     /* payload 11 22 33 */
    } else if (reg == 0xB1) {
        rxq.push_back(0x22 | (((sim_aor >> 8) & 0xff) << 8) | ((sim_aor & 0xff) << 16));
    } else if (reg == 0x0A) {
        rxq.push_back(0x21 | (0x9e << 8));
    }
    regs[B2L_DSIM_INTSRC / 4] |= (1u << 18);
    regs[B2L_DSIM_FIFOCTRL / 4] &= ~(1u << 12);
}

extern "C" bool b2l_panel_host_rd(uint32_t off, uint32_t *v)
{
    if (!simulate_reads || off != B2L_DSIM_RXFIFO || rxq.empty()) return false;
    *v = rxq.front();
    rxq.erase(rxq.begin());
    if (rxq.empty()) regs[B2L_DSIM_FIFOCTRL / 4] |= (1u << 12);
    return true;
}

static std::vector<uint32_t> payloads()
{
    std::vector<uint32_t> r;
    for (const auto &w : writes) if (w.off == B2L_DSIM_PAYLOAD) r.push_back(w.v);
    return r;
}

int main() {
    b2l_dsi = (volatile uint8_t *)regs;
    regs[B2L_DSIM_FIFOCTRL / 4] = (1u << 12) | (1u << 10) | (1u << 8);
    uint8_t ok1[3] = { 0xF0, 0x5A, 0x5A }, ok2[3] = { 0xB1, 0x06, 0x01 }, ok3[2] = { 0xF7, 0x03 };
    uint8_t key1on[3] = { 0x9F, 0xA5, 0xA5 }, key2off[3] = { 0xF0, 0xA5, 0xA5 }, key3on[3] = { 0xFC, 0x5A, 0x5A };
    uint8_t bad[][3] = { { 0x51, 0x01, 0x00 }, { 0xB1, 0x00, 0x00 }, { 0xB1, 0x0B, 0xCA }, { 0x53, 0x20, 0 },
                         { 0xF0, 0x5A, 0xA5 }, { 0x9F, 0x5A, 0xA5 }, { 0xFC, 0x12, 0x34 } };
    assert(b2l_dsi_allowed(ok1, 3) && b2l_dsi_allowed(ok2, 3) && b2l_dsi_allowed(ok3, 2));
    assert(b2l_dsi_allowed(key1on, 3) && b2l_dsi_allowed(key2off, 3) && b2l_dsi_allowed(key3on, 3));
    for (auto &b : bad) assert(!b2l_dsi_allowed(b, 3));
    assert(!b2l_dsi_allowed(ok3, 3) && !b2l_dsi_allowed(ok2, 4));
    for (unsigned v = 0; v < 0x10000; v++) { uint8_t c[3] = { 0xB1, (uint8_t)(v >> 8), (uint8_t)v }; assert(b2l_dsi_allowed(c, 3) == (v >= B2L_AOR_MIN && v <= B2L_AOR_MAX)); }
    assert(b2l_dsi_cmd(ok2, 3));
    assert(regs[B2L_DSIM_PAYLOAD / 4] == 0x0106B1 && regs[B2L_DSIM_PKTHDR / 4] == 0x0339);
    regs[B2L_DSIM_PAYLOAD / 4] = 0xdead;
    assert(!b2l_dsi_cmd(bad[0], 3) && b2l_dsi_dead && regs[B2L_DSIM_PAYLOAD / 4] == 0xdead);   // refused before the FIFO
    b2l_dsi_dead = false;
    regs[B2L_DSIM_FIFOCTRL / 4] = (1u << 12);   // payload FIFO never empties
    assert(!b2l_dsi_cmd(ok1, 3) && b2l_dsi_dead);
    // the header wait uses INTSRC bit28, not the stale FIFOCTRL empty bit
    b2l_dsi_dead = false;
    regs[B2L_DSIM_FIFOCTRL / 4] = (1u << 12) | (1u << 10) | (1u << 8);
    sim_ph_stuck = true;
    assert(!b2l_dsi_cmd(ok1, 3) && b2l_dsi_dead);
    sim_ph_stuck = false;
    // a long write also waits for the payload FIFO to drain after its header
    b2l_dsi_dead = false;
    regs[B2L_DSIM_FIFOCTRL / 4] = (1u << 12) | (1u << 10) | (1u << 8);
    sim_pl_stuck = true;
    assert(!b2l_dsi_cmd(ok1, 3) && b2l_dsi_dead);
    sim_pl_stuck = false;
    // S6E3FA7 reads unlock level 1+2+3 in order and lock 3+2+1 in reverse
    b2l_dsi_dead = false;
    regs[B2L_DSIM_FIFOCTRL / 4] = (1u << 12) | (1u << 10) | (1u << 8);
    writes.clear();
    assert(b2l_key3(true) && !b2l_dsi_dead);
    assert((payloads() == std::vector<uint32_t>{ 0xA5A59F, 0x5A5AF0, 0x5A5AFC }));
    writes.clear();
    assert(b2l_key3(false) && !b2l_dsi_dead);
    assert((payloads() == std::vector<uint32_t>{ 0xA5A5FC, 0xA5A5F0, 0x5A5A9F }));
    // the level-3 key exposes full ID (3 bytes) and AOR (2 bytes) reads
    simulate_reads = true;
    sim_aor = 0x04B2;
    b2l_dsi_dead = false;
    writes.clear();
    assert(b2l_key3(true));
    uint8_t id[3] = { 0, 0, 0 }, aorb[2] = { 0, 0 };
    assert(b2l_dsi_read(0x04, 3, id) == 3 && id[0] == 0x11 && id[1] == 0x22 && id[2] == 0x33);
    assert(b2l_dsi_read(0xB1, 2, aorb) == 2 && aorb[0] == 0x04 && aorb[1] == 0xB2);
    assert(b2l_key3(false) && !b2l_dsi_dead);
    // AOR write uses level-2 only; the readback uses level-3; both keys close
    writes.clear();
    sim_aor = 0x04B2;
    b2l_dsi_dead = false;
    assert(b2l_panel_set_aor(0x04B2, false));
    const std::vector<uint32_t> aor_seq = {
        0x5A5AF0, 0xB204B1, 0x000003F7, 0xA5A5F0,
        0xA5A59F, 0x5A5AF0, 0x5A5AFC,
        0xA5A5FC, 0xA5A5F0, 0x5A5A9F
    };
    assert(payloads() == aor_seq);
    // even a failed readback closes every key and turns DCS off
    writes.clear();
    sim_aor = 0x0014;
    b2l_dsi_dead = false;
    assert(!b2l_panel_set_aor(0x04B2, false));
    assert(b2l_dsi_dead && payloads() == aor_seq);
    simulate_reads = false;
    // B1L-0373: nits -> AOR over the whole slider, log scale
    uint32_t prev = 0xffff;
    for (uint64_t n = 0; n <= (2200ull << 16); n += 331) {
        uint32_t a = b2l_aor_for((uint32_t)n);
        assert(a >= B2L_AOR_MIN && a <= B2L_AOR_MAX && a <= prev);   // inside the normal table, floor kept, monotonic
        prev = a;
    }
    assert(b2l_aor_for(0) == b2l_bl_aor[0] && b2l_aor_for(1u << 16) == b2l_bl_aor[0] && b2l_aor_for(1060u << 16) == b2l_bl_aor[63] && b2l_aor_for(2175u << 16) == b2l_bl_aor[63]);
    assert(b2l_bl_aor[0] >= B2L_AOR_MAX - 4 && b2l_bl_aor[0] <= B2L_AOR_MAX);
    assert(b2l_bl_aor[63] >= B2L_AOR_MIN && b2l_bl_aor[63] <= B2L_AOR_MIN + 4);
    // bootloader start values outside the normal table are clamped for the slider, never written
    assert(b2l_panel_link_start(0x0000) == B2L_AOR_MIN);
    assert(b2l_panel_link_start(0x000C) == B2L_AOR_MIN);   // S6E3FA7 init AOR
    assert(b2l_panel_link_start(B2L_AOR_MIN) == B2L_AOR_MIN);
    assert(b2l_panel_link_start(0x04B2) == 0x04B2);
    assert(b2l_panel_link_start(B2L_AOR_MAX) == B2L_AOR_MAX);
    assert(b2l_panel_link_start(0xFFFF) == B2L_AOR_MAX);
    { uint32_t m = B2L_PANEL_VTOTAL - b2l_aor_for(33u << 16); assert(m > 300 && m < 400); }   // ~sqrt(1060) nits -> ~sqrt(47*(vtotal-20)) lines
    // S10e build 27: brightness-nits is 16.16 at every level; plain nits <= 2000 kept for hand tests
    assert(b2l_bl_nits_from_raw(11365869) == 11365869 && b2l_bl_nits_from_raw(672751) == 672751);
    assert(b2l_bl_nits_from_raw(173) == (173u << 16) && b2l_bl_nits_from_raw(2000) == (2000u << 16));
    assert(b2l_bl_nits_from_raw(2001) == 2001 && b2l_bl_nits_from_raw(1ull << 40) == 0xffffffffu);
    // the NVRAM value counts only until a live brightness-nits comes
    b2l_bl_req_lock = IOLockAlloc();
    b2l_panel_request(155u << 16, true); assert(b2l_bl_req == (155u << 16) && b2l_bl_req_seq == 1);
    b2l_panel_request(80u << 16, false); assert(b2l_bl_req == (80u << 16) && b2l_bl_req_seq == 2);
    b2l_panel_request(155u << 16, true); assert(b2l_bl_req == (80u << 16) && b2l_bl_req_seq == 2);
    puts("test-panel-dcs: ok");
}
