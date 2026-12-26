/* SPDX-License-Identifier: BSD-2-Clause
 * B2L BCM4773 sensorhub audit on SPI17, called once from B2LCPU.cpp after b2l_audio_probe().
 * Included after B2LAudio.h; it uses that file's SFR helpers and logging.
 *
 * Facts (LineageOS android_kernel_samsung_exynos9820 GPL, facts only):
 *  - ssp,BCM4773@0 on spi@10970000 (PERIC1 USI16, 64-byte FIFO, swap-mode, 25 MHz max, spi-cpol/spi-cpha
 *    => SPI mode 3). Board pinctrl: gph0-0/1/2 bus and gph0-3 auto CS, all function 2.
 *  - sensorhub sideband pins: gpa1-7 host_req function 0xf, gpa4-0 shub_int function 0xf,
 *    gpa0-5 batch_wake_irq function 1 (ALIVE), gpg4-1 mcu_req function 1, gpg4-2 mcu_resp function 0,
 *    gpg0-2 gps_pwr_en function 1 (PERIC0).
 *  - USI v2 mode register at 0x10821048 (usi_16): bit 1 selects SPI; CMU_PERIC1: GPIO_PCLK 0x2030,
 *    GPIO_QCH 0x3010, USI16 IPCLK 0x2108, PCLK 0x210c, QCH 0x3070, reset-sync gate 0x2080,
 *    MUX 0x2a0/0x2a8, DIV 0x1830; CMU_TOP PERIC0 bus 0x20bc, PERIC1 bus 0x20c4, ip 0x20c8.
 *
 * Boot-arg b2l_sensor: 0 off, 1 read-only audit (default). This stage only reads clocks, pins, XNU DT state
 * and SPI17/USI registers that are already clocked; it writes no hardware. XNU sees only the synthetic
 * device tree built by XnuLoader/DeviceTree.c, which has no SPI17/BCM4773 nodes, so the xnu_dt_* fields
 * are expected to be 0 and are diagnostics of that tree, not hardware failures. Enabling the sensorhub
 * requires its power rails, firmware download and a kernel transport (TODO, later stage).
 */
#ifndef B2L_SENSOR_H
#define B2L_SENSOR_H

#define B2L_SEN_CMU_TOP_PA       B2L_AUD_CMU_TOP_PA
#define B2L_SEN_TOP_PERIC0_BUS   0x20bcu
#define B2L_SEN_TOP_PERIC1_BUS   B2L_AUD_TOP_PERIC1_BUS
#define B2L_SEN_TOP_PERIC1_IP    B2L_AUD_TOP_PERIC1_IP
#define B2L_SEN_CMU_PERIC1_PA    B2L_AUD_CMU_PERIC1_PA
#define B2L_SEN_P1_GPIO_PCLK     B2L_AUD_P1_GPIO_PCLK
#define B2L_SEN_P1_GPIO_QCH      B2L_AUD_P1_GPIO_QCH
#define B2L_SEN_P1_IPCLK         0x2108u
#define B2L_SEN_P1_PCLK          0x210cu
#define B2L_SEN_P1_QCH           0x3070u
#define B2L_SEN_P1_RSTSYNC       0x2080u
#define B2L_SEN_P1_MUX           0x02a0u
#define B2L_SEN_P1_MUX2          0x02a8u
#define B2L_SEN_P1_DIV           0x1830u
#define B2L_SEN_SPI17_PA         0x10970000ULL
#define B2L_SEN_USI16_PA         0x10821000ULL
#define B2L_SEN_USI_MODE_OFF     0x48u
#define B2L_SEN_PERIC1_GPH0      0x0e0u
#define B2L_SEN_ALIVE_GPA0       0x000u
#define B2L_SEN_ALIVE_GPA1       0x020u
#define B2L_SEN_ALIVE_GPA4       0x080u
#define B2L_SEN_PERIC0_GPG0      0x080u
#define B2L_SEN_PERIC0_GPG4      0x0e0u
#define B2L_SEN_SPI_CH_CFG       0x00u
#define B2L_SEN_SPI_CLK_CFG      0x04u
#define B2L_SEN_SPI_MODE_CFG     0x08u
#define B2L_SEN_SPI_SLAVE_SEL    0x0cu
#define B2L_SEN_SPI_INT_EN       0x10u
#define B2L_SEN_SPI_STATUS       0x14u
#define B2L_SEN_SPI_PACKET_CNT   0x20u
#define B2L_SEN_SPI_SWAP_CFG     0x28u
#define B2L_SEN_SPI_FB_CLK       0x2cu
#define B2L_SEN_SPI_USI_CON      0xc4u
#define B2L_SEN_SPI_USI_OPTION   0xc8u

static void b2l_sen_bank(volatile uint8_t *pin, uint32_t off, const char *name, uint32_t *con, uint32_t *dat)
{
    *con = b2l_aud_rd(pin, off);
    *dat = b2l_aud_rd(pin, off + 0x4);
    b2l_diag_record("B2L SENSOR: %s con=%08x dat=%02x pud=%08x drv=%08x\n", name, *con, *dat,
        b2l_aud_rd(pin, off + 0x8), b2l_aud_rd(pin, off + 0xc));
}

static bool b2l_sen_dt_status(const char *path, bool *present)
{
    DTEntry e;
    const void *v = nullptr;
    unsigned sz = 0;
    *present = SecureDTLookupEntry(nullptr, path, &e) == kSuccess;
    if (!*present) return false;
    if (SecureDTGetProperty(e, "status", &v, &sz) != kSuccess || !v || sz < 4) return true;
    return memcmp(v, "okay", 4) == 0;
}

static bool b2l_sen_dt_compat(const char *path, const char *want, unsigned want_len, bool *present)
{
    DTEntry e;
    const void *v = nullptr;
    unsigned sz = 0;
    *present = SecureDTLookupEntry(nullptr, path, &e) == kSuccess;
    if (!*present) return false;
    if (SecureDTGetProperty(e, "compatible", &v, &sz) != kSuccess || !v || sz < want_len) return false;
    return memcmp(v, want, want_len) == 0;
}

static void b2l_sensor_probe(void)
{
    uint32_t level = 1;   /* 1 = read-only audit (default) */
    PE_parse_boot_argn("b2l_sensor", &level, sizeof(level));
    if (!level) { b2l_diag_record("B2L SENSOR: off (b2l_sensor=0)\n"); return; }

    volatile uint8_t *top = (volatile uint8_t *)ml_io_map(B2L_SEN_CMU_TOP_PA, 0x3000);
    volatile uint8_t *alive = (volatile uint8_t *)ml_io_map(B2L_AUD_ALIVE_PIN_PA, 0x1000);
    if (!top || !alive) { b2l_diag_record("B2L SENSOR: map failed\n"); return; }

    uint32_t t_bus0 = b2l_aud_rd(top, B2L_SEN_TOP_PERIC0_BUS);
    uint32_t t_bus = b2l_aud_rd(top, B2L_SEN_TOP_PERIC1_BUS), t_ip = b2l_aud_rd(top, B2L_SEN_TOP_PERIC1_IP);
    b2l_diag_record("B2L SENSOR: cmu_top peric0_bus=%08x peric1_bus=%08x peric1_ip=%08x\n", t_bus0, t_bus, t_ip);

    /* ALIVE pinctrl is always-on; read the three sideband banks. */
    uint32_t gpa0_con, gpa0_dat, gpa1_con, gpa1_dat, gpa4_con, gpa4_dat;
    b2l_sen_bank(alive, B2L_SEN_ALIVE_GPA0, "gpa0(ssp batch wake=5)", &gpa0_con, &gpa0_dat);
    b2l_sen_bank(alive, B2L_SEN_ALIVE_GPA1, "gpa1(ssp host req=7)", &gpa1_con, &gpa1_dat);
    b2l_sen_bank(alive, B2L_SEN_ALIVE_GPA4, "gpa4(ssp shub int=0)", &gpa4_con, &gpa4_dat);
    (void)gpa0_dat; (void)gpa1_dat; (void)gpa4_dat;

    uint32_t gpg0_con = 0, gpg0_dat = 0, gpg4_con = 0, gpg4_dat = 0;
    bool p0_ok = false;
    if (b2l_aud_gate_open(t_bus0)) {
        volatile uint8_t *p0 = (volatile uint8_t *)ml_io_map(B2L_AUD_PERIC0_PIN_PA, 0x1000);
        if (p0) {
            p0_ok = true;
            b2l_sen_bank(p0, B2L_SEN_PERIC0_GPG0, "gpg0(ssp gps pwr en=2)", &gpg0_con, &gpg0_dat);
            b2l_sen_bank(p0, B2L_SEN_PERIC0_GPG4, "gpg4(ssp mcu req=1 resp=2)", &gpg4_con, &gpg4_dat);
        } else {
            b2l_diag_record("B2L SENSOR: PERIC0 pinctrl map failed\n");
        }
    } else {
        b2l_diag_record("B2L SENSOR: peric0 bus gate closed, gpg0/gpg4 not read\n");
    }

    uint32_t gph0_con = 0, gph0_dat = 0, umode = 0, ucon = 0, uopt = 0;
    bool p1_ok = false, regs = false;
    if (b2l_aud_gate_open(t_bus)) {
        volatile uint8_t *cmu = (volatile uint8_t *)ml_io_map(B2L_SEN_CMU_PERIC1_PA, 0x4000);
        if (!cmu) { b2l_diag_record("B2L SENSOR: CMU_PERIC1 map failed\n"); return; }
        uint32_t g_gpio = b2l_aud_rd(cmu, B2L_SEN_P1_GPIO_PCLK), q_gpio = b2l_aud_rd(cmu, B2L_SEN_P1_GPIO_QCH);
        uint32_t g_ip = b2l_aud_rd(cmu, B2L_SEN_P1_IPCLK), g_pc = b2l_aud_rd(cmu, B2L_SEN_P1_PCLK);
        uint32_t q_usi = b2l_aud_rd(cmu, B2L_SEN_P1_QCH), g_rst = b2l_aud_rd(cmu, B2L_SEN_P1_RSTSYNC);
        b2l_diag_record("B2L SENSOR: cmu_peric1 gpio_pclk=%08x gpio_qch=%08x usi16 ipclk=%08x pclk=%08x qch=%08x rst=%08x mux=%08x/%08x div=%08x\n",
            g_gpio, q_gpio, g_ip, g_pc, q_usi, g_rst,
            b2l_aud_rd(cmu, B2L_SEN_P1_MUX), b2l_aud_rd(cmu, B2L_SEN_P1_MUX2), b2l_aud_rd(cmu, B2L_SEN_P1_DIV));
        if (b2l_aud_gate_open(g_gpio) && b2l_aud_qch_open(q_gpio)) {
            volatile uint8_t *p1 = (volatile uint8_t *)ml_io_map(B2L_AUD_PERIC1_PIN_PA, 0x1000);
            if (p1) {
                p1_ok = true;
                b2l_sen_bank(p1, B2L_SEN_PERIC1_GPH0, "gph0(spi17 bus=0/1/2 cs=3)", &gph0_con, &gph0_dat);
            } else {
                b2l_diag_record("B2L SENSOR: PERIC1 pinctrl map failed\n");
            }
        } else {
            b2l_diag_record("B2L SENSOR: gpio_peric1 gate/qch closed, gph0 not read\n");
        }
        regs = b2l_aud_gate_open(t_ip) && b2l_aud_gate_open(g_ip) && b2l_aud_gate_open(g_pc) && b2l_aud_qch_open(q_usi);
        if (regs) {
            volatile uint8_t *spi = (volatile uint8_t *)ml_io_map(B2L_SEN_SPI17_PA, 0x1000);
            volatile uint8_t *usi = (volatile uint8_t *)ml_io_map(B2L_SEN_USI16_PA, 0x1000);
            if (spi && usi) {
                uint32_t ch = b2l_aud_rd(spi, B2L_SEN_SPI_CH_CFG), clk = b2l_aud_rd(spi, B2L_SEN_SPI_CLK_CFG);
                uint32_t mode = b2l_aud_rd(spi, B2L_SEN_SPI_MODE_CFG), ss = b2l_aud_rd(spi, B2L_SEN_SPI_SLAVE_SEL);
                uint32_t ie = b2l_aud_rd(spi, B2L_SEN_SPI_INT_EN), st = b2l_aud_rd(spi, B2L_SEN_SPI_STATUS);
                uint32_t pc = b2l_aud_rd(spi, B2L_SEN_SPI_PACKET_CNT), sw = b2l_aud_rd(spi, B2L_SEN_SPI_SWAP_CFG);
                uint32_t fb = b2l_aud_rd(spi, B2L_SEN_SPI_FB_CLK);
                umode = b2l_aud_rd(usi, B2L_SEN_USI_MODE_OFF);
                ucon = b2l_aud_rd(spi, B2L_SEN_SPI_USI_CON);
                uopt = b2l_aud_rd(spi, B2L_SEN_SPI_USI_OPTION);
                b2l_diag_record("B2L SENSOR: spi17 ch=%08x clk=%08x mode=%08x ss=%08x int=%08x st=%08x pcnt=%08x swap=%08x fb=%08x usi_con=%08x opt=%08x mode_reg=%08x\n",
                    ch, clk, mode, ss, ie, st, pc, sw, fb, ucon, uopt, umode);
            } else {
                b2l_diag_record("B2L SENSOR: spi17/usi map failed\n");
            }
        }
    } else {
        b2l_diag_record("B2L SENSOR: peric1 bus gate closed, CMU_PERIC1/controller not read\n");
    }

    bool parent = false, child = false, parent_ok, child_compat, child_ok;
    parent_ok = b2l_sen_dt_status("/amba/spi@10970000", &parent);
    child_compat = b2l_sen_dt_compat("/amba/spi@10970000/BCM4773@0", "ssp,BCM4773", 11, &child);
    child_ok = b2l_sen_dt_status("/amba/spi@10970000/BCM4773@0", &child);
    uint32_t freq = 0;
    const void *fv = nullptr;
    unsigned fsz = 0;
    DTEntry ce;
    if (child && SecureDTLookupEntry(nullptr, "/amba/spi@10970000/BCM4773@0", &ce) == kSuccess &&
        SecureDTGetProperty(ce, "spi-max-frequency", &fv, &fsz) == kSuccess && fv && fsz == 4) {
        uint32_t be;
        memcpy(&be, fv, 4);
        freq = __builtin_bswap32(be);
    }
    b2l_diag_record("B2L SENSOR: verdict spi17_regs=%d peric0_pins=%d peric1_pins=%d pins gph0_fn=%u%u%u%u batch_fn=%u hostreq_fn=%u shubint_fn=%u gpspwr_fn=%u mcu_req_fn=%u mcu_resp_fn=%u usi_mode=%08x (spi=%d) usi_reset=%d xnu_dt_parent=%d/%d xnu_dt_child=%d xnu_dt_compat=%d/%d xnu_dt_max_hz=%u (synthetic tree, nodes absent = expected)\n",
        regs, (int)p0_ok, (int)p1_ok,
        b2l_aud_pin_fn(gph0_con, 0), b2l_aud_pin_fn(gph0_con, 1), b2l_aud_pin_fn(gph0_con, 2), b2l_aud_pin_fn(gph0_con, 3),
        b2l_aud_pin_fn(gpa0_con, 5), b2l_aud_pin_fn(gpa1_con, 7), b2l_aud_pin_fn(gpa4_con, 0),
        b2l_aud_pin_fn(gpg0_con, 2), b2l_aud_pin_fn(gpg4_con, 1), b2l_aud_pin_fn(gpg4_con, 2),
        umode, (umode & 2u) != 0, (int)(ucon & 1u),
        (int)parent, (int)parent_ok, (int)child, (int)(child_compat ? 1 : 0), (int)child_ok, freq);
    if (p1_ok && !(gph0_dat & 0xfu) && (umode & 2u) && regs)
        b2l_diag_record("B2L SENSOR: note gph0 dat=%02x, SPI17 lines are not actively driven high by the sensorhub yet\n", gph0_dat);
    if (level > 1)
        b2l_diag_record("B2L SENSOR: level %u > 1, only the read-only audit exists (transport/firmware is a later stage)\n", level);
}
#endif /* B2L_SENSOR_H */
