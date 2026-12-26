/* SPDX-License-Identifier: BSD-2-Clause
 * B2L S5000AP (SIPC 5.0) modem bring-up audit, called once from B2LCPU.cpp after b2l_audio_probe().
 * Included after B2LAudio.h; it uses that file's SFR helpers and logging.
 *
 * Facts (LineageOS android_kernel_samsung_exynos9820 GPL, facts only):
 *  - mif_pdata compatible "sec_modem,modem_pdata": regs offset 0x10000, DIT 0x1a2a0000 size 0x10000,
 *    SYSREG_BUSC 0x1a220000 size 0x2000; IRQs CP2AP_WAKEUP 375, DIT_BUS_ERR 68, DIT_RX_DONE 67,
 *    DIT_TX_DONE 66; ap2cp_cfg_addr 0x15020000; mif,name "s5000ap", modem_type 11, ipc_version 50,
 *    link_types 0x200 (SHMEM), link_name "shmem", link_attrs 0x7c9.
 *  - revision straps: CP gpg3-4..1, AP gpg1-5..2 (PERIC0).
 *  - mailbox_cp@15920000 (size 0x180), shmem (samsung,exynos-shm_ipc); reserved memory: modem_if
 *    0xf0000000+0xb900000, cp_ram_logging 0xfb900000+0x2000000, modem_spare 0xd0000000+0x1600000.
 *  - CMU_CMU (0x1a240000) gates APM_BUS 0x2018, BUSC_BUS 0x2020; CMU_BUSC (0x1a200000): SYSREG_BUSC PCLK
 *    0x2130, DIT PCLKM 0x2008, PCLKS 0x200c, ICLKL2A 0x2034, QCH DIT 0x30d0, QCH SYSREG_BUSC 0x31a4;
 *    CMU_APM (0x15800000): mailbox APM_CP 0x2060/QCH 0x3070, AP_CP 0x2068/QCH 0x3078,
 *    AP_CP_S 0x206c/QCH 0x307c.
 *
 * Boot-arg b2l_modem: 0 off, 1 read-only audit (default). It only reads clocks, pins, XNU DT properties
 * and (when already clocked) DIT/SYSREG_BUSC status; it writes no hardware and does not power the CP, load
 * modem firmware or open a SIPC channel (TODO, later stages). XNU sees only the synthetic device tree
 * built by XnuLoader/DeviceTree.c, which has no /mif_pdata, /mailbox_cp, /shmem or modem reserved-memory
 * nodes, so the xnu_dt_* fields are expected to be 0 and are diagnostics of that tree, not failures.
 */
#ifndef B2L_MODEM_H
#define B2L_MODEM_H

#define B2L_MOD_CMU_TOP_PA       B2L_AUD_CMU_TOP_PA
#define B2L_MOD_TOP_PERIC0_BUS   0x20bcu
#define B2L_MOD_TOP_APM_BUS      0x2018u
#define B2L_MOD_TOP_BUSC_BUS     0x2020u
#define B2L_MOD_CMU_BUSC_PA      0x1a200000ULL
#define B2L_MOD_BUSC_CMU_PCLK    0x2000u
#define B2L_MOD_BUSC_DIT_PCLKM   0x2008u
#define B2L_MOD_BUSC_DIT_PCLKS   0x200cu
#define B2L_MOD_BUSC_DIT_ICLK    0x2034u
#define B2L_MOD_BUSC_SYSREG_PCLK 0x2130u
#define B2L_MOD_BUSC_DIT_QCH     0x30d0u
#define B2L_MOD_BUSC_SYSREG_QCH  0x31a4u
#define B2L_MOD_CMU_APM_PA       0x15800000ULL
#define B2L_MOD_APM_MBX_APM_CP   0x2060u
#define B2L_MOD_APM_MBX_AP_CP    0x2068u
#define B2L_MOD_APM_MBX_AP_CP_S  0x206cu
#define B2L_MOD_APM_MBX_APM_QCH  0x3070u
#define B2L_MOD_APM_MBX_QCH      0x3078u
#define B2L_MOD_APM_MBX_S_QCH    0x307cu
#define B2L_MOD_DIT_PA           0x1a2a0000ULL
#define B2L_MOD_SYSREG_PA        0x1a220000ULL
#define B2L_MOD_DIT_INT_PENDING  0x54u
#define B2L_MOD_DIT_STATUS       0x58u
#define B2L_MOD_DIT_BUS_ERROR    0x5cu
#define B2L_MOD_PERIC0_GPG3      0x060u
#define B2L_MOD_PERIC0_GPG1      0x0a0u

static void b2l_mod_bank(volatile uint8_t *pin, uint32_t off, const char *name, uint32_t *con, uint32_t *dat)
{
    *con = b2l_aud_rd(pin, off);
    *dat = b2l_aud_rd(pin, off + 0x4);
    b2l_diag_record("B2L MODEM: %s con=%08x dat=%02x pud=%08x drv=%08x\n", name, *con, *dat,
        b2l_aud_rd(pin, off + 0x8), b2l_aud_rd(pin, off + 0xc));
}

static bool b2l_mod_dt_status(const char *path, bool *present)
{
    DTEntry e;
    const void *v = nullptr;
    unsigned sz = 0;
    *present = SecureDTLookupEntry(nullptr, path, &e) == kSuccess;
    if (!*present) return false;
    if (SecureDTGetProperty(e, "status", &v, &sz) != kSuccess || !v || sz < 4) return true;
    return memcmp(v, "okay", 4) == 0;
}

static bool b2l_mod_dt_compat(const char *path, const char *want, unsigned want_len, bool *present)
{
    DTEntry e;
    const void *v = nullptr;
    unsigned sz = 0;
    *present = SecureDTLookupEntry(nullptr, path, &e) == kSuccess;
    if (!*present) return false;
    if (SecureDTGetProperty(e, "compatible", &v, &sz) != kSuccess || !v || sz < want_len) return false;
    return memcmp(v, want, want_len) == 0;
}

static bool b2l_mod_dt_u32(DTEntry e, const char *name, uint32_t *out)
{
    const void *v = nullptr;
    unsigned sz = 0;
    if (SecureDTGetProperty(e, name, &v, &sz) != kSuccess || !v || sz != 4) return false;
    uint32_t be;
    memcpy(&be, v, 4);
    *out = __builtin_bswap32(be);
    return true;
}

static void b2l_modem_probe(void)
{
    uint32_t level = 1;   /* 1 = read-only audit (default) */
    PE_parse_boot_argn("b2l_modem", &level, sizeof(level));
    if (!level) { b2l_diag_record("B2L MODEM: off (b2l_modem=0)\n"); return; }

    volatile uint8_t *top = (volatile uint8_t *)ml_io_map(B2L_MOD_CMU_TOP_PA, 0x3000);
    if (!top) { b2l_diag_record("B2L MODEM: map failed\n"); return; }

    uint32_t t_peric0 = b2l_aud_rd(top, B2L_MOD_TOP_PERIC0_BUS);
    uint32_t t_apm = b2l_aud_rd(top, B2L_MOD_TOP_APM_BUS), t_busc = b2l_aud_rd(top, B2L_MOD_TOP_BUSC_BUS);
    b2l_diag_record("B2L MODEM: cmu_top peric0_bus=%08x apm_bus=%08x busc_bus=%08x\n", t_peric0, t_apm, t_busc);

    uint32_t cp_con = 0, cp_dat = 0, ap_con = 0, ap_dat = 0;
    bool pins_ok = false;
    if (b2l_aud_gate_open(t_peric0)) {
        volatile uint8_t *p0 = (volatile uint8_t *)ml_io_map(B2L_AUD_PERIC0_PIN_PA, 0x1000);
        if (p0) {
            pins_ok = true;
            b2l_mod_bank(p0, B2L_MOD_PERIC0_GPG3, "gpg3(cp rev=4..1)", &cp_con, &cp_dat);
            b2l_mod_bank(p0, B2L_MOD_PERIC0_GPG1, "gpg1(ap rev=5..2)", &ap_con, &ap_dat);
        } else {
            b2l_diag_record("B2L MODEM: PERIC0 pinctrl map failed\n");
        }
    } else {
        b2l_diag_record("B2L MODEM: peric0 bus gate closed, revision pins not read\n");
    }

    bool busc_regs = false, apm_regs = false, dit_on = false, sysreg_on = false;
    if (b2l_aud_gate_open(t_busc)) {
        volatile uint8_t *busc = (volatile uint8_t *)ml_io_map(B2L_MOD_CMU_BUSC_PA, 0x4000);
        if (!busc) { b2l_diag_record("B2L MODEM: CMU_BUSC map failed\n"); return; }
        uint32_t g_self = b2l_aud_rd(busc, B2L_MOD_BUSC_CMU_PCLK);
        uint32_t g_dit_m = b2l_aud_rd(busc, B2L_MOD_BUSC_DIT_PCLKM), g_dit_s = b2l_aud_rd(busc, B2L_MOD_BUSC_DIT_PCLKS);
        uint32_t g_dit_i = b2l_aud_rd(busc, B2L_MOD_BUSC_DIT_ICLK), g_sys = b2l_aud_rd(busc, B2L_MOD_BUSC_SYSREG_PCLK);
        uint32_t q_dit = b2l_aud_rd(busc, B2L_MOD_BUSC_DIT_QCH), q_sys = b2l_aud_rd(busc, B2L_MOD_BUSC_SYSREG_QCH);
        b2l_diag_record("B2L MODEM: cmu_busc self=%08x dit pclkm=%08x pclks=%08x iclk=%08x sysreg_pclk=%08x qch_dit=%08x qch_sysreg=%08x\n",
            g_self, g_dit_m, g_dit_s, g_dit_i, g_sys, q_dit, q_sys);
        busc_regs = true;
        dit_on = b2l_aud_gate_open(g_dit_m) && b2l_aud_gate_open(g_dit_s) && b2l_aud_gate_open(g_dit_i) && b2l_aud_qch_open(q_dit);
        sysreg_on = b2l_aud_gate_open(g_sys) && b2l_aud_qch_open(q_sys);
        if (dit_on) {
            volatile uint8_t *dit = (volatile uint8_t *)ml_io_map(B2L_MOD_DIT_PA, 0x1000);
            if (dit)
                b2l_diag_record("B2L MODEM: dit int_pending=%08x status=%08x bus_error=%08x\n",
                    b2l_aud_rd(dit, B2L_MOD_DIT_INT_PENDING), b2l_aud_rd(dit, B2L_MOD_DIT_STATUS),
                    b2l_aud_rd(dit, B2L_MOD_DIT_BUS_ERROR));
            else
                b2l_diag_record("B2L MODEM: DIT map failed\n");
        }
        if (sysreg_on) {
            volatile uint8_t *sys = (volatile uint8_t *)ml_io_map(B2L_MOD_SYSREG_PA, 0x2000);
            if (sys)
                b2l_diag_record("B2L MODEM: sysreg_busc dit_clk=%08x/%08x\n",
                    b2l_aud_rd(sys, 0x1700), b2l_aud_rd(sys, 0x1704));
            else
                b2l_diag_record("B2L MODEM: SYSREG_BUSC map failed\n");
        }
    } else {
        b2l_diag_record("B2L MODEM: busc bus gate closed, CMU_BUSC/DIT not read\n");
    }
    if (b2l_aud_gate_open(t_apm)) {
        volatile uint8_t *apm = (volatile uint8_t *)ml_io_map(B2L_MOD_CMU_APM_PA, 0x4000);
        if (apm) {
            uint32_t g1 = b2l_aud_rd(apm, B2L_MOD_APM_MBX_APM_CP), g2 = b2l_aud_rd(apm, B2L_MOD_APM_MBX_AP_CP);
            uint32_t g3 = b2l_aud_rd(apm, B2L_MOD_APM_MBX_AP_CP_S), q1 = b2l_aud_rd(apm, B2L_MOD_APM_MBX_APM_QCH);
            uint32_t q2 = b2l_aud_rd(apm, B2L_MOD_APM_MBX_QCH), q3 = b2l_aud_rd(apm, B2L_MOD_APM_MBX_S_QCH);
            b2l_diag_record("B2L MODEM: cmu_apm mailbox apm_cp=%08x ap_cp=%08x ap_cp_s=%08x qch=%08x/%08x/%08x\n",
                g1, g2, g3, q1, q2, q3);
            apm_regs = b2l_aud_gate_open(g1) && b2l_aud_gate_open(g2) && b2l_aud_gate_open(g3) &&
                b2l_aud_qch_open(q1) && b2l_aud_qch_open(q2) && b2l_aud_qch_open(q3);
        } else {
            b2l_diag_record("B2L MODEM: CMU_APM map failed\n");
        }
    } else {
        b2l_diag_record("B2L MODEM: apm bus gate closed, CMU_APM mailbox not read\n");
    }

    bool mif = false, mbx = false, shm = false, rmem_if = false, rmem_log = false, rmem_spare = false;
    bool mif_compat = b2l_mod_dt_compat("/mif_pdata", "sec_modem,modem_pdata", 21, &mif);
    bool mif_ok = b2l_mod_dt_status("/mif_pdata", &mif);
    bool mbx_ok = b2l_mod_dt_status("/mailbox_cp", &mbx);
    bool shm_ok = b2l_mod_dt_status("/shmem", &shm);
    (void)b2l_mod_dt_status("/reserved-memory/modem_if", &rmem_if);
    (void)b2l_mod_dt_status("/reserved-memory/cp_ram_logging", &rmem_log);
    (void)b2l_mod_dt_status("/reserved-memory/modem_spare", &rmem_spare);
    uint32_t mtype = 0, ipc = 0, ltypes = 0, mnet = 0, hand = 0;
    bool name_ok = false;
    DTEntry me;
    if (mif && SecureDTLookupEntry(nullptr, "/mif_pdata", &me) == kSuccess) {
        const void *v = nullptr;
        unsigned sz = 0;
        if (SecureDTGetProperty(me, "mif,name", &v, &sz) == kSuccess && v && sz >= 7 &&
            memcmp(v, "s5000ap", 7) == 0)
            name_ok = true;
        (void)b2l_mod_dt_u32(me, "mif,modem_type", &mtype);
        (void)b2l_mod_dt_u32(me, "mif,ipc_version", &ipc);
        (void)b2l_mod_dt_u32(me, "mif,link_types", &ltypes);
        (void)b2l_mod_dt_u32(me, "mif,modem_net", &mnet);
        (void)b2l_mod_dt_u32(me, "mif,use_handover", &hand);
    }
    b2l_diag_record("B2L MODEM: xnu_dt mif=%d/%d/%d name=%d type=%u ipc=%u links=%x net=%u handover=%u mbx=%d/%d shm=%d/%d rmem=%d%d%d (synthetic tree, nodes absent = expected)\n",
        (int)mif, (int)mif_ok, (int)mif_compat, (int)name_ok, mtype, ipc, ltypes, mnet, hand,
        (int)mbx, (int)mbx_ok, (int)shm, (int)shm_ok, (int)rmem_if, (int)rmem_log, (int)rmem_spare);
    b2l_diag_record("B2L MODEM: verdict busc_regs=%d apm_regs=%d dit_clk=%d sysreg_clk=%d pins=%d cp_fn=%u%u%u%u cp_dat=%02x ap_fn=%u%u%u%u ap_dat=%02x\n",
        (int)busc_regs, (int)apm_regs, (int)dit_on, (int)sysreg_on, (int)pins_ok,
        b2l_aud_pin_fn(cp_con, 4), b2l_aud_pin_fn(cp_con, 3), b2l_aud_pin_fn(cp_con, 2), b2l_aud_pin_fn(cp_con, 1),
        (unsigned)((cp_dat >> 1) & 0xfu),
        b2l_aud_pin_fn(ap_con, 5), b2l_aud_pin_fn(ap_con, 4), b2l_aud_pin_fn(ap_con, 3), b2l_aud_pin_fn(ap_con, 2),
        (unsigned)((ap_dat >> 2) & 0xfu));
    if (level > 1)
        b2l_diag_record("B2L MODEM: level %u > 1, only the read-only audit exists (CP power/firmware/SIPC are later stages)\n", level);
}
#endif /* B2L_MODEM_H */
