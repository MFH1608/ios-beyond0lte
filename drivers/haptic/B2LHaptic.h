/* SPDX-License-Identifier: BSD-2-Clause */
/* B1L-0357: the vibrator. Included by B2LCPU.cpp after B2LAudio.h; it uses the MAX77705 bus of B2LBattery.h.
 * Facts (Samsung max77705_haptic.c / pwm-samsung.c / cmucal-sfr.c, facts only): the LRA is driven by the MAX77705
 * motor driver (MCONFIG 0x66:0x10, MOTOR_EN bit6, MOTOR_LRA bit7, DIVIDER_128 bit1) fed by SoC PWM timer 1
 * (pwm@10510000); beyond0lte uses a 37 741 ns period and 75 % duty (linear 0832RC, haptic,period=37741,
 * haptic,reg2=0x82); other boards keep the 48 828 ns fallback. PWM clock: CMU_PERIC0 0x10400000 +0x2020 (gate),
 * +0x3014 (QCH). Fed by /dev/hakios-haptic (b2l_audio_seed.h): s16 mono 48 kHz from the audio plug-in's "Actuator".
 * Limits: 2000 ms on at most, then 500 ms off. Off on any bus fault, for good. Kill switch: b2l_haptic=0. */
#ifndef B2L_HAPTIC_H
#define B2L_HAPTIC_H

/* B2LBattery.h owns the MAX77705 HSI2C bus now; the haptic driver shares it through these. */
extern "C" bool b2l_batt_reg_read(uint8_t addr, uint8_t reg, uint8_t *out, unsigned n);
extern "C" bool b2l_batt_reg_write(uint8_t addr, uint8_t reg, uint8_t value);

#define B2L_HAP_MAX      0x66
#define B2L_HAP_MAIN1    0x02
#define B2L_HAP_MCONFIG  0x10
#define B2L_PWM_PA       0x10510000
#define B2L_PERIC0_PA    0x10400000
#define B2L_PWM_GATE     0x2020
#define B2L_PWM_QCH      0x3014
#define B2L_MCFG_LRA     0x80                    /* MOTOR_LRA */
#define B2L_MCFG_DIV128  0x02                    /* DIVIDER_128 */
#define B2L_MCFG_MOTOR   0x40                    /* MOTOR_EN */

static volatile uint8_t *b2l_pwm;
static uint32_t b2l_pwm_cnt;                     /* counts per B2L_HAPTIC_PERIOD_NS */
static uint8_t b2l_mcfg_off = B2L_MCFG_LRA | B2L_MCFG_DIV128;  /* derived at start from the actual register */
static volatile uint64_t b2l_hap_until;          /* mach time the motor may run to */
static volatile uint32_t b2l_hap_peak;
static volatile bool b2l_hap_ready, b2l_hap_dead;
static unsigned b2l_hap_said;

static uint32_t b2l_hap_rd(volatile uint8_t *p, uint32_t o) { return *(volatile uint32_t *)(p + o); }
static void b2l_hap_wr(volatile uint8_t *p, uint32_t o, uint32_t v) { *(volatile uint32_t *)(p + o) = v; __asm__ volatile ("dsb sy" ::: "memory"); }
static uint32_t b2l_pwm_rd(uint32_t o) { return *(volatile uint32_t *)(b2l_pwm + o); }
static void b2l_pwm_wr(uint32_t o, uint32_t v) { *(volatile uint32_t *)(b2l_pwm + o) = v; }

/* peak 256..32767 -> duty 50..75 %: never more than the DT's own 75 % (no overdrive) */
static uint32_t b2l_hap_cmp(uint32_t cnt, uint32_t peak)
{
    if (peak > 32767) peak = 32767;
    uint32_t duty = cnt / 2 + (uint32_t)((uint64_t)(cnt / 4) * peak / 32767);
    return cnt - duty - 1;
}

/* One MAX77705 motor register; B2LBattery.h locks the shared HSI2C bus per transaction. */
static bool b2l_hap_read(uint8_t reg, uint8_t *out)
{
    return b2l_batt_reg_read(B2L_HAP_MAX, reg, out, 1);
}

static void b2l_pwm_run(bool on, uint32_t peak)
{
    uint32_t tcon = b2l_pwm_rd(0x08) & ~(0xbu << 8);     /* keeps the inverter as S-Boot left it (Samsung sets it too) */
    if (!on) { b2l_pwm_wr(0x08, tcon); return; }
    b2l_pwm_wr(0x18, b2l_pwm_cnt - 1);
    b2l_pwm_wr(0x1C, b2l_hap_cmp(b2l_pwm_cnt, peak));
    b2l_pwm_wr(0x08, tcon | (1u << 9));                  /* manual update */
    b2l_pwm_wr(0x08, tcon | (1u << 11) | (1u << 8));     /* autoreload + start */
}

/* MCONFIG write, read back; false = the motor driver is not as expected: everything stops */
static bool b2l_hap_motor(bool on)
{
    if (b2l_hap_dead) return false;
    uint8_t want = on ? (uint8_t)(b2l_mcfg_off | B2L_MCFG_MOTOR) : b2l_mcfg_off;
    uint8_t back = 0xff;
    bool ok = b2l_batt_reg_write(B2L_HAP_MAX, B2L_HAP_MCONFIG, want) && b2l_hap_read(B2L_HAP_MCONFIG, &back);
    if (ok && back == want) return true;
    b2l_diag_record("B2L HAPTIC: mconfig %02x not taken (read %x): driver off\n", want, back);
    return false;
}

static void b2l_hap_stop(void)
{
    b2l_hap_motor(false);
    b2l_hap_dead = true;
    if (b2l_pwm) b2l_pwm_run(false, 0);
}

extern "C" void b2l_haptic_feed(uint32_t peak, uint32_t frames)
{
    if (!b2l_hap_ready || b2l_hap_dead || peak < 256) return;   /* HakiOS SILENT_BELOW */
    uint64_t us = (uint64_t)frames * 1000000 / 48000;
    if (us < 30000) us = 30000;                                 /* HakiOS ACTIVE_US */
    uint64_t now = mach_absolute_time(), d;
    nanoseconds_to_absolutetime(us * 1000, &d);
    if (now + d > b2l_hap_until) b2l_hap_until = now + d;
    if (peak > b2l_hap_peak) b2l_hap_peak = peak;
    thread_wakeup((event_t)&b2l_hap_until);
}

static void b2l_hap_thread(void *, wait_result_t)
{
    bool on = false;
    uint64_t since = 0, rest_until = 0, ms;
    for (;;) {
        uint64_t now = mach_absolute_time();
        bool want = now < b2l_hap_until && now >= rest_until;
        if (on) { absolutetime_to_nanoseconds(now - since, &ms); ms /= 1000000; }
        if (on && ms >= 2000) {                                       /* ios-pipa: 2 s at most, then 0.5 s rest */
            nanoseconds_to_absolutetime(500ULL * 1000000, &rest_until); rest_until += now;
            want = false;
        }
        if (want != on) {
            if (want) b2l_pwm_run(true, b2l_hap_peak);
            if (!b2l_hap_motor(want)) { b2l_hap_stop(); return; }
            if (!want) { b2l_pwm_run(false, 0); b2l_hap_peak = 0; }
            on = want; since = now;
            if (b2l_hap_said < 20) { b2l_hap_said++; b2l_diag_record("B2L HAPTIC: motor %s\n", on ? "on" : "off"); }
        }
        if (on || now < b2l_hap_until) { IOSleep(10); continue; }
        assert_wait((event_t)&b2l_hap_until, THREAD_UNINT);
        if (mach_absolute_time() < b2l_hap_until) clear_wait(current_thread(), THREAD_AWAKENED);
        else thread_block(THREAD_CONTINUE_NULL);
    }
}

/* called from the battery driver's peripheral thread once its bus works (B2LBattery.h) */
extern "C" void b2l_haptic_start(void)
{
    uint32_t enable = 1, test = 1;
    PE_parse_boot_argn("b2l_haptic", &enable, sizeof(enable));
    PE_parse_boot_argn("b2l_haptic_test", &test, sizeof(test));
    if (!enable) { b2l_diag_record("B2L HAPTIC: off (b2l_haptic=0)\n"); return; }
    uint8_t main1 = 0, mcfg = 0;
    if (!b2l_hap_read(B2L_HAP_MAIN1, &main1) || !b2l_hap_read(B2L_HAP_MCONFIG, &mcfg)) {
        b2l_diag_record("B2L HAPTIC: bus read failed: no vibrator\n");
        return;
    }
    /* MAINCTRL1.BIASEN gates the motor driver; enable it only if S-Boot left it off. */
    if (!(main1 & 0x80)) {
        uint8_t want = (uint8_t)(main1 | 0x80), back = 0;
        if (!b2l_batt_reg_write(B2L_HAP_MAX, B2L_HAP_MAIN1, want) || !b2l_hap_read(B2L_HAP_MAIN1, &back) || !(back & 0x80)) {
            b2l_diag_record("B2L HAPTIC: main1 %x -> %x bias not taken: no vibrator\n", main1, back);
            return;
        }
        b2l_diag_record("B2L HAPTIC: main1 %x -> %x bias on\n", main1, back);
    }
    /* Keep the other MCONFIG bits, enforce LRA + DIVIDER_128 and leave the motor off. */
    uint8_t want = (uint8_t)((mcfg & ~B2L_MCFG_MOTOR) | B2L_MCFG_LRA | B2L_MCFG_DIV128), back = 0;
    if (!b2l_batt_reg_write(B2L_HAP_MAX, B2L_HAP_MCONFIG, want) || !b2l_hap_read(B2L_HAP_MCONFIG, &back) ||
        (back & (B2L_MCFG_MOTOR | B2L_MCFG_LRA | B2L_MCFG_DIV128)) != (B2L_MCFG_LRA | B2L_MCFG_DIV128)) {
        b2l_diag_record("B2L HAPTIC: mconfig %x -> %x not LRA/div128: no vibrator\n", mcfg, back);
        return;
    }
    b2l_mcfg_off = (uint8_t)(back & ~B2L_MCFG_MOTOR);
    const uint32_t period_ns = B2L_HAPTIC_PERIOD_NS;
    b2l_diag_record("B2L HAPTIC: main1 %x mconfig %x -> %x (off %x, period %u ns)\n",
        main1, mcfg, back, b2l_mcfg_off, period_ns);
    volatile uint8_t *cmu = (volatile uint8_t *)ml_io_map(B2L_PERIC0_PA, 0x4000);
    if (!cmu) return;
    uint32_t gate = b2l_hap_rd(cmu, B2L_PWM_GATE), qch = b2l_hap_rd(cmu, B2L_PWM_QCH);
    if (!b2l_aud_gate_open(gate)) { b2l_hap_wr(cmu, B2L_PWM_GATE, gate | (1u << 21)); }   /* CG_VAL, as B2LAudio.h does */
    if (!b2l_aud_gate_open(b2l_hap_rd(cmu, B2L_PWM_GATE)) || !b2l_aud_qch_open(qch)) {
        b2l_diag_record("B2L HAPTIC: pwm clock gate %x qch %x stays closed: no vibrator\n", b2l_hap_rd(cmu, B2L_PWM_GATE), qch);
        return;
    }
    b2l_pwm = (volatile uint8_t *)ml_io_map(B2L_PWM_PA, 0x1000);
    if (!b2l_pwm) return;
    uint32_t tcfg0 = b2l_pwm_rd(0x00), tcfg1 = b2l_pwm_rd(0x04);
    /* B1L-0359: the timer's clock is measured, motor off (0358: 26 MHz assumed, nothing felt): one-shot count down
     * from 0xffffffff for 2 ms, read on TCNTO1 (0x20). */
    uint32_t tcon0 = b2l_pwm_rd(0x08), keep = tcon0 & ~(0xbu << 8);
    b2l_pwm_wr(0x18, 0xffffffffu); b2l_pwm_wr(0x1C, 0);
    b2l_pwm_wr(0x08, keep | (1u << 9));
    b2l_pwm_wr(0x08, keep | (1u << 8));
    uint32_t c0 = b2l_pwm_rd(0x20); uint64_t t0 = mach_absolute_time();
    IODelay(2000);
    uint32_t c1 = b2l_pwm_rd(0x20); uint64_t t1 = mach_absolute_time(), ns;
    b2l_pwm_wr(0x08, keep);
    absolutetime_to_nanoseconds(t1 - t0, &ns);
    uint64_t hz = ns ? (uint64_t)(c0 - c1) * 1000000000ULL / ns : 0;
    b2l_pwm_cnt = (uint32_t)(hz * period_ns / 1000000000ULL);
    b2l_diag_record("B2L HAPTIC: gate %x->%x qch %x tcfg0 %x tcfg1 %x tcon %x | timer %llu Hz (%u in %llu ns) -> %u counts per %u ns period\n",
        gate, b2l_hap_rd(cmu, B2L_PWM_GATE), qch, tcfg0, tcfg1, tcon0, hz, c0 - c1, ns, b2l_pwm_cnt, period_ns);
    if (b2l_pwm_cnt > 100000) { b2l_diag_record("B2L HAPTIC: timer too fast to trust: no vibrator\n"); return; }
    if (b2l_pwm_cnt < 20) { b2l_diag_record("B2L HAPTIC: pwm too coarse: no vibrator\n"); return; }
    b2l_hap_ready = true;
    thread_t th;
    if (kernel_thread_start(b2l_hap_thread, nullptr, &th) != KERN_SUCCESS) { b2l_hap_ready = false; return; }
    thread_deallocate(th);
    if (test) { b2l_haptic_feed(20000, 300 * 48); b2l_diag_record("B2L HAPTIC: boot pulse 300 ms\n"); }
}
#endif
