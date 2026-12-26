/* SPDX-License-Identifier: BSD-2-Clause
 * B2L Madera / CS47L93 headphone codec audit on SPI2, called once from B2LCPU.cpp after b2l_audio_probe().
 * Included after B2LAudio.h; it uses that file's SFR helpers and logging.
 *
 * Facts (LineageOS android_kernel_samsung_exynos9820 GPL, facts only):
 *  - cs47l93@0 on spi@10470000 (PERIC0 USI01, 64-byte FIFO, swap-mode, clk_from_cmu, 25 MHz max,
 *    SPI mode 0: no spi-cpol/spi-cpha), manual chip select on gpp0-7 (controller-data
 *    samsung,spi-chip-select-mode = 0, feedback delay 1), bus pins gpp0-6/5/4, all function 2.
 *  - reset gpg1-0 (active low, function 1; S-Boot leaves it input/low), IRQ gpa2-2 (ALIVE, function 0xf).
 *  - USI v2 mode register at 0x1042100c: bit 1 selects SPI; CMU_PERIC0: GPIO_PCLK 0x2018, GPIO_QCH 0x3008,
 *    USI01 IPCLK 0x207c, PCLK 0x2080, QCH 0x302c, MUX 0x1a0/0x1a8, DIV 0x1808;
 *    CMU_TOP PERIC0 bus 0x20bc, ip 0x20c0.
 *  - regmap reg_bits=32, pad_bits=16, val_bits=16, big-endian; read flag 0x80 in the first address byte.
 *    An 8-byte full-duplex transfer carries 4-byte address + 2 pad + 2 read bytes; MADERA_SOFTWARE_RESET (0x00)
 *    returns the silicon ID 0x6371 (CS47L92/CS47L93 family), MADERA_HARDWARE_REVISION (0x01) bits 7:0 the revision.
 *  - headphone jack detection is the codec's access-detect block (cirrus,accdet acc@1, jd-use-jd2, hs-mic, micd-*).
 *
 * Boot-arg b2l_madera: 0 off, 1 read-only audit (default), 2 audit + gated silicon-ID/revision read over SPI2,
 * 3 stage 2 plus a write-path check and the DT access-detect/jack register setup with readback.
 * Stage 2 temporarily opens only the clocks/pins it needs, checks the codec rails through ACPM MFD (S2MPS19
 * PMIC speedy type 0x01, channel 2), enables LDO18 (vdd_codec_1p2, reg 0x57: DCVDD/CPVDD2) only when its mode
 * is not ON, pulses reset gpg1-0 low then high, sets the SPI2 divider to its slowest setting (/16) to stay far
 * below the 25 MHz limit, performs two 8-byte transfers (reg 0x00, 0x01), then restores the LDO18 mode, every
 * saved SFR, pin, reset and gate to the value found. Stage 3 additionally toggles a harmless sample-rate bit
 * and restores it to prove the write path, programs the DT access-detect/jack fields (GP switch, MICD
 * start/rate/dbtime/sense/gnd/bias, HPD ground, debounce, JD1/JD2, clamp mode), samples IRQ1_RAW_STATUS_7
 * and MICD raw registers after the 300 ms debounce, then restores every saved codec register before reset.
 * It never enables the codec audio path, never loads firmware and never routes headphone audio; that remains
 * a later stage (TODO).
 */
#ifndef B2L_MADERA_H
#define B2L_MADERA_H

#define B2L_MAD_SPI2_PA          0x10470000ULL
#define B2L_MAD_USI1_PA          0x10421000ULL
#define B2L_MAD_USI_MODE_OFF     0x0cu
#define B2L_MAD_CMU_TOP_PA       B2L_AUD_CMU_TOP_PA
#define B2L_MAD_CMU_PERIC0_PA    0x10400000ULL
#define B2L_MAD_TOP_PERIC0_BUS   0x20bcu
#define B2L_MAD_TOP_PERIC0_IP    0x20c0u
#define B2L_MAD_P0_GPIO_PCLK     0x2018u
#define B2L_MAD_P0_GPIO_QCH      0x3008u
#define B2L_MAD_P0_IPCLK         0x207cu
#define B2L_MAD_P0_PCLK          0x2080u
#define B2L_MAD_P0_QCH           0x302cu
#define B2L_MAD_P0_MUX           0x01a0u
#define B2L_MAD_P0_MUX2          0x01a8u
#define B2L_MAD_P0_DIV           0x1808u
#define B2L_MAD_PERIC0_GPP0      0x000u
#define B2L_MAD_PERIC0_GPG1      0x0a0u
#define B2L_MAD_ALIVE_GPA2       0x040u
#define B2L_MAD_SPI_CH_CFG       0x00u
#define B2L_MAD_SPI_CLK_CFG      0x04u
#define B2L_MAD_SPI_MODE_CFG     0x08u
#define B2L_MAD_SPI_SLAVE_SEL    0x0cu
#define B2L_MAD_SPI_INT_EN       0x10u
#define B2L_MAD_SPI_STATUS       0x14u
#define B2L_MAD_SPI_TX_DATA      0x18u
#define B2L_MAD_SPI_RX_DATA      0x1cu
#define B2L_MAD_SPI_PACKET_CNT   0x20u
#define B2L_MAD_SPI_PENDING_CLR  0x24u
#define B2L_MAD_SPI_SWAP_CFG     0x28u
#define B2L_MAD_SPI_FB_CLK       0x2cu
#define B2L_MAD_SPI_USI_CON      0xc4u
#define B2L_MAD_SPI_USI_OPTION   0xc8u
#define B2L_MAD_PMIC_LDO17_CTRL  0x56u    /* vdd_pmic_codec_1p8 (AVDD/DBVDD1/CPVDD1), always-on/boot-on */
#define B2L_MAD_PMIC_LDO18_CTRL  0x57u    /* vdd_codec_1p2 (DCVDD/CPVDD2), not always-on/boot-on in DT */
#define B2L_MAD_PMIC_LDO_MODE_SH  6u
#define B2L_MAD_PMIC_LDO_MODE_MSK 0xc0u
#define B2L_MAD_PMIC_LDO_MODE_ON  0xc0u
#define B2L_MAD_REG_SAMPLE_RATE_1 0x0102u
#define B2L_MAD_REG_HEADPHONE_DETECT_0 0x0299u
#define B2L_MAD_REG_MIC_DETECT_1_CONTROL_0 0x02a2u
#define B2L_MAD_REG_MIC_DETECT_1_CONTROL_1 0x02a3u
#define B2L_MAD_REG_MIC_DETECT_1_CONTROL_3 0x02a5u
#define B2L_MAD_REG_MIC_DETECT_1_CONTROL_4 0x02abu
#define B2L_MAD_REG_MICD_CLAMP_CONTROL 0x02c6u
#define B2L_MAD_REG_GP_SWITCH_1 0x02c8u
#define B2L_MAD_REG_JACK_DETECT_ANALOGUE 0x02d3u
#define B2L_MAD_REG_OUTPUT_PATH_CONFIG_2 0x041au
#define B2L_MAD_REG_IRQ1_RAW_STATUS_7 0x1886u
#define B2L_MAD_REG_INTERRUPT_DEBOUNCE_7 0x1a06u

static inline uint8_t b2l_mad_rd8(volatile uint8_t *b, uint32_t off)
{
    return *(volatile uint8_t *)(b + off);
}
static inline void b2l_mad_wr8(volatile uint8_t *b, uint32_t off, uint8_t v)
{
    *(volatile uint8_t *)(b + off) = v;
    __asm__ volatile("dsb sy" ::: "memory");
}

static void b2l_mad_bank(volatile uint8_t *pin, uint32_t off, const char *name, uint32_t *con, uint32_t *dat)
{
    *con = b2l_aud_rd(pin, off);
    *dat = b2l_aud_rd(pin, off + 0x4);
    b2l_diag_record("B2L MADERA: %s con=%08x dat=%02x pud=%08x drv=%08x\n", name, *con, *dat,
        b2l_aud_rd(pin, off + 0x8), b2l_aud_rd(pin, off + 0xc));
}

static void b2l_mad_pin(volatile uint8_t *pin, uint32_t bank, unsigned p, unsigned fn, unsigned pud, unsigned drv)
{
    uint32_t con = b2l_aud_rd(pin, bank), pv = b2l_aud_rd(pin, bank + 0x8), dv = b2l_aud_rd(pin, bank + 0xc);
    uint32_t sh = p * 4;
    b2l_aud_wr(pin, bank, (con & ~(0xfu << sh)) | ((fn & 0xfu) << sh));
    b2l_aud_wr(pin, bank + 0x8, (pv & ~(0xfu << sh)) | ((pud & 0xfu) << sh));
    b2l_aud_wr(pin, bank + 0xc, (dv & ~(0xfu << sh)) | ((drv & 0xfu) << sh));
}

/* Force a gate/clock value open only if software currently forced it closed; save the original. */
static bool b2l_mad_gate(volatile uint8_t *b, uint32_t off, uint32_t *saved, bool *changed)
{
    uint32_t g = b2l_aud_rd(b, off);
    *saved = g;
    *changed = false;
    if (!b2l_aud_gate_open(g)) {
        b2l_aud_wr(b, off, g | (1u << 21));
        *changed = true;
    }
    return b2l_aud_gate_open(b2l_aud_rd(b, off));
}

static bool b2l_mad_qch(volatile uint8_t *b, uint32_t off, uint32_t *saved, bool *changed)
{
    uint32_t q = b2l_aud_rd(b, off);
    *saved = q;
    *changed = false;
    if (!b2l_aud_qch_open(q)) {
        b2l_aud_wr(b, off, q | 3u);
        *changed = true;
    }
    return b2l_aud_qch_open(b2l_aud_rd(b, off));
}

static const uint32_t b2l_mad_gate_off[3] = { B2L_MAD_P0_GPIO_PCLK, B2L_MAD_P0_IPCLK, B2L_MAD_P0_PCLK };
static const uint32_t b2l_mad_qch_off[2] = { B2L_MAD_P0_GPIO_QCH, B2L_MAD_P0_QCH };

static bool b2l_mad_open_clocks(volatile uint8_t *cmu, uint32_t *sv_gate, bool *ch_gate, uint32_t *sv_qch, bool *ch_qch)
{
    bool ok = true;
    for (unsigned i = 0; i < 3; ++i)
        ok = b2l_mad_gate(cmu, b2l_mad_gate_off[i], &sv_gate[i], &ch_gate[i]) && ok;
    for (unsigned i = 0; i < 2; ++i)
        ok = b2l_mad_qch(cmu, b2l_mad_qch_off[i], &sv_qch[i], &ch_qch[i]) && ok;
    return ok;
}

static void b2l_mad_restore_clocks(volatile uint8_t *cmu, uint32_t *sv_gate, bool *ch_gate, uint32_t *sv_qch, bool *ch_qch)
{
    for (unsigned i = 0; i < 2; ++i)
        if (ch_qch[i]) b2l_aud_wr(cmu, b2l_mad_qch_off[i], sv_qch[i]);
    for (unsigned i = 0; i < 3; ++i)
        if (ch_gate[i]) b2l_aud_wr(cmu, b2l_mad_gate_off[i], sv_gate[i]);
}

static void b2l_mad_spi_flush(volatile uint8_t *spi)
{
    uint32_t ch = b2l_aud_rd(spi, B2L_MAD_SPI_CH_CFG);
    b2l_aud_wr(spi, B2L_MAD_SPI_CH_CFG, ch & ~0x3u);          /* RXCH/TXCH off */
    b2l_aud_wr(spi, B2L_MAD_SPI_PACKET_CNT, 0);
    ch = b2l_aud_rd(spi, B2L_MAD_SPI_CH_CFG);
    b2l_aud_wr(spi, B2L_MAD_SPI_CH_CFG, (ch | (1u << 5)) & ~(1u << 6));  /* SW_RST, HS off */
    for (unsigned i = 0; i < 1000; ++i) {
        uint32_t st = b2l_aud_rd(spi, B2L_MAD_SPI_STATUS);
        if (((st >> 6) & 0x7fu) == 0) break;
        IODelay(1);
    }
    for (unsigned i = 0; i < 1000; ++i) {
        uint32_t st = b2l_aud_rd(spi, B2L_MAD_SPI_STATUS);
        if (((st >> 15) & 0x7fu) == 0) break;
        (void)b2l_aud_rd(spi, B2L_MAD_SPI_RX_DATA);
    }
    ch = b2l_aud_rd(spi, B2L_MAD_SPI_CH_CFG);
    b2l_aud_wr(spi, B2L_MAD_SPI_CH_CFG, ch & ~(1u << 5));
    uint32_t mode = b2l_aud_rd(spi, B2L_MAD_SPI_MODE_CFG);
    b2l_aud_wr(spi, B2L_MAD_SPI_MODE_CFG, mode & ~((1u << 1) | (1u << 2)));
}

/* One Madera 16-bit SPI frame: 4-byte BE address (read bit 0x80), 2 pad bytes, 2 value/read bytes. */
static bool b2l_mad_frame16(volatile uint8_t *spi, uint16_t reg, bool write, uint16_t wval,
    uint16_t *out, uint32_t *status_out)
{
    uint8_t tx[8] = { (uint8_t)(write ? 0x00u : 0x80u), 0x00u, (uint8_t)((reg >> 8) & 0xffu),
        (uint8_t)(reg & 0xffu), 0, 0, (uint8_t)(wval >> 8), (uint8_t)(wval & 0xffu) };
    uint8_t rx[8];
    uint32_t ch = b2l_aud_rd(spi, B2L_MAD_SPI_CH_CFG);
    ch &= ~((1u << 6) | (1u << 5) | (1u << 4) | (1u << 3) | (1u << 2) | (1u << 0));  /* HS, SW_RST, SLAVE, CPOL, CPHA, TXCH off */
    uint32_t mode = b2l_aud_rd(spi, B2L_MAD_SPI_MODE_CFG);
    mode &= ~((3u << 29) | (3u << 17) | (1u << 0) | (1u << 1) | (1u << 2));  /* 8-bit TSZ, no 4BURST/DMA */
    mode &= ~(0x3ffu << 19);
    mode |= (0x3ffu << 19);                                   /* trail count as the reference driver */
    b2l_aud_wr(spi, B2L_MAD_SPI_SWAP_CFG, 0);                  /* 8-bit swap-mode writes 0 */
    b2l_aud_wr(spi, B2L_MAD_SPI_FB_CLK, 1);                    /* samsung,spi-feedback-delay = 1 */
    b2l_aud_wr(spi, B2L_MAD_SPI_SLAVE_SEL, 1);                 /* SIG_INACT: deselected between frames */
    b2l_aud_wr(spi, B2L_MAD_SPI_PACKET_CNT, b2l_aud_rd(spi, B2L_MAD_SPI_PACKET_CNT) & ~(1u << 16));
    b2l_aud_wr(spi, B2L_MAD_SPI_PACKET_CNT, 8u);
    b2l_aud_wr(spi, B2L_MAD_SPI_PACKET_CNT, b2l_aud_rd(spi, B2L_MAD_SPI_PACKET_CNT) | (1u << 16));
    b2l_aud_wr(spi, B2L_MAD_SPI_MODE_CFG, mode);
    for (unsigned i = 0; i < 8; ++i)
        b2l_mad_wr8(spi, B2L_MAD_SPI_TX_DATA, tx[i]);
    b2l_aud_wr(spi, B2L_MAD_SPI_MODE_CFG, mode);
    b2l_aud_wr(spi, B2L_MAD_SPI_SLAVE_SEL, 0);                 /* manual CS, active low: select */
    b2l_aud_wr(spi, B2L_MAD_SPI_CH_CFG, ch | (1u << 1) | (1u << 0));  /* RXCH+TXCH once the FIFO is loaded */
    uint32_t st = 0;
    bool ok = false;
    for (unsigned i = 0; i < 2000; ++i) {
        st = b2l_aud_rd(spi, B2L_MAD_SPI_STATUS);
        if (((st >> 15) & 0x7fu) >= 8u) { ok = true; break; }
        IODelay(10);
    }
    if (status_out) *status_out = st;
    if (!ok) {
        b2l_diag_record("B2L MADERA: reg %04x %s timeout status=%08x tx_lvl=%u rx_lvl=%u\n", reg,
            write ? "write" : "read", st,
            (unsigned)((st >> 6) & 0x7fu), (unsigned)((st >> 15) & 0x7fu));
        b2l_aud_wr(spi, B2L_MAD_SPI_SLAVE_SEL, 1);
        b2l_mad_spi_flush(spi);
        return false;
    }
    for (unsigned i = 0; i < 8; ++i)
        rx[i] = b2l_mad_rd8(spi, B2L_MAD_SPI_RX_DATA);
    b2l_aud_wr(spi, B2L_MAD_SPI_SLAVE_SEL, 1);                 /* SIG_INACT: release the codec */
    b2l_mad_spi_flush(spi);
    if (write) {
        if (out) *out = 0;
    } else {
        *out = (uint16_t)(((uint16_t)rx[6] << 8) | rx[7]);
    }
    return true;
}

static bool b2l_mad_read16(volatile uint8_t *spi, uint16_t reg, uint16_t *out, uint32_t *status_out)
{
    return b2l_mad_frame16(spi, reg, false, 0, out, status_out);
}

static bool b2l_mad_write16(volatile uint8_t *spi, uint16_t reg, uint16_t val, uint32_t *status_out)
{
    return b2l_mad_frame16(spi, reg, true, val, 0, status_out);
}

/* Read-modify-write one 16-bit register and verify the readback. */
static bool b2l_mad_rmw16(volatile uint8_t *spi, uint16_t reg, uint16_t mask, uint16_t bits,
    uint16_t *before, uint16_t *after)
{
    uint16_t orig = 0, want, got = 0;
    uint32_t st = 0;
    if (!b2l_mad_read16(spi, reg, &orig, &st)) return false;
    want = (uint16_t)((orig & ~mask) | (bits & mask));
    if (!b2l_mad_write16(spi, reg, want, &st)) return false;
    if (!b2l_mad_read16(spi, reg, &got, &st)) return false;
    if (before) *before = orig;
    if (after) *after = got;
    return got == want;
}

/* Stage 3: verify the write path, apply the beyond0lte access-detect/jack DT fields, sample the
 * raw jack/MICD status after the 300 ms debounce, then put every touched register back. */
static void b2l_madera_stage3(volatile uint8_t *spi)
{
    b2l_diag_record("B2L MADERA: stage 3 write check and access-detect/jack setup, restores all registers\n");
    uint16_t sr_orig = 0, sr_probe = 0, sr_restore = 0;
    uint32_t st = 0;
    bool r_ok = b2l_mad_read16(spi, B2L_MAD_REG_SAMPLE_RATE_1, &sr_orig, &st);
    bool w_ok = r_ok && b2l_mad_write16(spi, B2L_MAD_REG_SAMPLE_RATE_1,
        (uint16_t)(sr_orig ^ 1u), &st);
    bool b_ok = w_ok && b2l_mad_read16(spi, B2L_MAD_REG_SAMPLE_RATE_1, &sr_probe, &st);
    bool rr_ok = r_ok && b2l_mad_write16(spi, B2L_MAD_REG_SAMPLE_RATE_1, sr_orig, &st);
    bool rb_ok = rr_ok && b2l_mad_read16(spi, B2L_MAD_REG_SAMPLE_RATE_1, &sr_restore, &st);
    b2l_diag_record("B2L MADERA: stage3 write reg=%04x orig=%04x probe=%04x read=%04x restore=%04x ok=%d\n",
        B2L_MAD_REG_SAMPLE_RATE_1, sr_orig, (uint16_t)(sr_orig ^ 1u), sr_probe, sr_restore,
        (int)(r_ok && w_ok && b_ok && rr_ok && rb_ok && sr_probe == (uint16_t)(sr_orig ^ 1u) &&
              sr_restore == sr_orig));
    if (!(r_ok && w_ok && b_ok && rr_ok && rb_ok && sr_restore == sr_orig))
        b2l_diag_record("B2L MADERA: stage3 abort, SPI write path not usable\n");
    else {
        struct b2l_mad_reg { uint16_t reg, mask, bits, orig, now; bool ok; };
        struct b2l_mad_reg set[] = {
            /* DT: cirrus,gpsw = <3 0> */
            { B2L_MAD_REG_GP_SWITCH_1, 0x0003u, 0x0003u, 0, 0, false },
            /* DT: bias-start-time=1, rate=7, bias=4, dbtime=1 (MICD_ENA stays off) */
            { B2L_MAD_REG_MIC_DETECT_1_CONTROL_1, 0xfff2u, 0x1742u, 0, 0, false },
            /* DT: micd-configs = <0 1 4 0 1>: src=0, gnd=1 */
            { B2L_MAD_REG_MIC_DETECT_1_CONTROL_0, 0x00f7u, 0x0001u, 0, 0, false },
            { B2L_MAD_REG_HEADPHONE_DETECT_0, 0x0007u, 0x0001u, 0, 0, false },
            /* output=2: OUT2/HP ground select = hp_gnd=1 */
            { B2L_MAD_REG_OUTPUT_PATH_CONFIG_2, 0x0007u, 0x0001u, 0, 0, false },
            /* DT: jd-use-jd2: JD1/JD2/MICD clamp debounce */
            { B2L_MAD_REG_INTERRUPT_DEBOUNCE_7, 0x0015u, 0x0015u, 0, 0, false },
            /* DT: micd-clamp-mode=0x8 (JD1L_JD2L) */
            { B2L_MAD_REG_MICD_CLAMP_CONTROL, 0x000fu, 0x0008u, 0, 0, false },
            /* DT: jd-use-jd2: enable JD1 and JD2 analogue detect */
            { B2L_MAD_REG_JACK_DETECT_ANALOGUE, 0x0003u, 0x0003u, 0, 0, false },
        };
        const unsigned n = (unsigned)(sizeof(set) / sizeof(set[0]));
        bool all_ok = true;
        for (unsigned i = 0; i < n; ++i) {
            uint16_t before = 0, after = 0;
            bool ok = b2l_mad_rmw16(spi, set[i].reg, set[i].mask, set[i].bits, &before, &after);
            set[i].orig = before; set[i].now = after; set[i].ok = ok;
            all_ok = all_ok && ok;
            b2l_diag_record("B2L MADERA: stage3 accdet reg=%04x %04x->%04x read=%04x ok=%d\n",
                set[i].reg, before, (uint16_t)((before & ~set[i].mask) | (set[i].bits & set[i].mask)),
                after, (int)ok);
        }
        IODelay(30000);   /* DT init-delay-ms = 30 */
        IODelay(300000);  /* DT micd-detect-debounce-ms = 300 */
        uint16_t raw = 0, c3 = 0, c4 = 0;
        bool raw_ok = b2l_mad_read16(spi, B2L_MAD_REG_IRQ1_RAW_STATUS_7, &raw, &st);
        bool c3_ok = b2l_mad_read16(spi, B2L_MAD_REG_MIC_DETECT_1_CONTROL_3, &c3, &st);
        bool c4_ok = b2l_mad_read16(spi, B2L_MAD_REG_MIC_DETECT_1_CONTROL_4, &c4, &st);
        int present = raw_ok ? (int)((raw & 0x0010u) != 0) : -1;   /* MICD_CLAMP_RISE_STS1, jd-use-jd2 */
        b2l_diag_record("B2L MADERA: stage3 jack raw_ok=%d raw=%04x present=%d jd1 r/f=%u/%u jd2 r/f=%u/%u clamp r/f=%u/%u\n",
            (int)raw_ok, raw, present, (unsigned)(raw & 1u), (unsigned)((raw >> 1) & 1u),
            (unsigned)((raw >> 2) & 1u), (unsigned)((raw >> 3) & 1u),
            (unsigned)((raw >> 4) & 1u), (unsigned)((raw >> 5) & 1u));
        b2l_diag_record("B2L MADERA: stage3 micd ctrl3_ok=%d ctrl3=%04x ctrl4_ok=%d ctrl4=%04x all_ok=%d\n",
            (int)c3_ok, c3, (int)c4_ok, c4, (int)all_ok);
        bool restore_ok = true;
        for (unsigned i = n; i-- > 0;) {
            uint16_t back = 0;
            bool ok = b2l_mad_write16(spi, set[i].reg, set[i].orig, &st) &&
                b2l_mad_read16(spi, set[i].reg, &back, &st) && back == set[i].orig;
            if (!ok) {
                restore_ok = false;
                b2l_diag_record("B2L MADERA: stage3 restore reg=%04x want=%04x got=%04x failed\n",
                    set[i].reg, set[i].orig, back);
            }
        }
        b2l_diag_record("B2L MADERA: stage3 restored accdet entries=%u ok=%d\n", n, (int)restore_ok);
    }
}

static int b2l_mad_ldo18_restore(uint8_t sv, uint32_t out[4])
{
    return b2l_pmic_mfd(B2L_MAD_PMIC_LDO18_CTRL, 2 /* FUNC_UPDATE */,
        (uint32_t)(sv & B2L_MAD_PMIC_LDO_MODE_MSK) | ((uint32_t)B2L_MAD_PMIC_LDO_MODE_MSK << 8), out);
}

static void b2l_madera_stage2(volatile uint8_t *top, uint32_t t_bus, uint32_t t_ip, uint32_t level)
{
    b2l_diag_record("B2L MADERA: stage 2 reads silicon ID/revision over SPI2, restores all state\n");
    uint32_t sv_top_bus = t_bus, sv_top_ip = t_ip;
    bool ch_top_bus = false, ch_top_ip = false;
    if (!b2l_mad_gate(top, B2L_MAD_TOP_PERIC0_BUS, &sv_top_bus, &ch_top_bus) ||
        !b2l_mad_gate(top, B2L_MAD_TOP_PERIC0_IP, &sv_top_ip, &ch_top_ip)) {
        b2l_diag_record("B2L MADERA: stage2 abort, peric0 top gates stay closed bus=%08x ip=%08x\n",
            b2l_aud_rd(top, B2L_MAD_TOP_PERIC0_BUS), b2l_aud_rd(top, B2L_MAD_TOP_PERIC0_IP));
        if (ch_top_bus) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_BUS, sv_top_bus);
        if (ch_top_ip) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_IP, sv_top_ip);
        return;
    }
    volatile uint8_t *cmu = (volatile uint8_t *)ml_io_map(B2L_MAD_CMU_PERIC0_PA, 0x4000);
    volatile uint8_t *spi = (volatile uint8_t *)ml_io_map(B2L_MAD_SPI2_PA, 0x1000);
    volatile uint8_t *usi = (volatile uint8_t *)ml_io_map(B2L_MAD_USI1_PA, 0x1000);
    volatile uint8_t *p0 = (volatile uint8_t *)ml_io_map(B2L_SOC_GPIO_PERIC0_PA, 0x1000);
    if (!cmu || !spi || !usi || !p0) {
        b2l_diag_record("B2L MADERA: stage2 map failed\n");
        if (ch_top_bus) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_BUS, sv_top_bus);
        if (ch_top_ip) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_IP, sv_top_ip);
        return;
    }

    uint32_t sv_gate[3], sv_qch[2];
    bool ch_gate[3], ch_qch[2];
    bool clocks = b2l_mad_open_clocks(cmu, sv_gate, ch_gate, sv_qch, ch_qch);
    uint32_t sv_div = b2l_aud_rd(cmu, B2L_MAD_P0_DIV);
    bool div_ok = false;
    if (clocks) {
        b2l_aud_wr(cmu, B2L_MAD_P0_DIV, (sv_div & ~0xfu) | 0xfu);    /* DIVRATIO bits 3:0, slowest /16 */
        for (unsigned i = 0; i < 1000; ++i) {
            if (!(b2l_aud_rd(cmu, B2L_MAD_P0_DIV) & (1u << 16))) { div_ok = true; break; }
            IODelay(10);
        }
    }
    b2l_diag_record("B2L MADERA: stage2 clocks=%d div=%08x->%08x (%s) mux=%08x/%08x\n",
        clocks, sv_div, b2l_aud_rd(cmu, B2L_MAD_P0_DIV), div_ok ? "ready" : "busy",
        b2l_aud_rd(cmu, B2L_MAD_P0_MUX), b2l_aud_rd(cmu, B2L_MAD_P0_MUX2));
    if (!clocks || !div_ok) {
        b2l_aud_wr(cmu, B2L_MAD_P0_DIV, sv_div);
        b2l_mad_restore_clocks(cmu, sv_gate, ch_gate, sv_qch, ch_qch);
        if (ch_top_bus) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_BUS, sv_top_bus);
        if (ch_top_ip) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_IP, sv_top_ip);
        return;
    }

    /* Codec rails through ACPM MFD: LDO17 (1.8 V) is always-on/boot-on in DT and must be enabled;
     * LDO18 (1.2 V) is not, so enable it temporarily only if its mode is not ON and restore it afterwards. */
    uint32_t c17[4] = {0}, c18[4] = {0};
    int e17 = b2l_pmic_mfd(B2L_MAD_PMIC_LDO17_CTRL, 0, 0, c17);
    int e18 = b2l_pmic_mfd(B2L_MAD_PMIC_LDO18_CTRL, 0, 0, c18);
    uint8_t ldo17 = (uint8_t)((c17[1] >> 8) & 0xffu), ldo18 = (uint8_t)((c18[1] >> 8) & 0xffu);
    uint8_t sv_ldo18 = ldo18;
    bool ldo18_changed = false;
    uint32_t ldo17_mode = (ldo17 >> B2L_MAD_PMIC_LDO_MODE_SH) & 3u;
    uint32_t ldo18_mode = (ldo18 >> B2L_MAD_PMIC_LDO_MODE_SH) & 3u;
    uint32_t ldo17_vsel = ldo17 & 0x3fu, ldo18_vsel = ldo18 & 0x3fu;
    b2l_diag_record("B2L MADERA: stage2 rails e17=%d ldo17=%02x mode=%u vsel=%02x (%u mV) e18=%d ldo18=%02x mode=%u vsel=%02x (%u mV)\n",
        e17, ldo17, ldo17_mode, ldo17_vsel, (700000u + ldo17_vsel * 25000u + 500u) / 1000u,
        e18, ldo18, ldo18_mode, ldo18_vsel, (700000u + ldo18_vsel * 12500u + 500u) / 1000u);
    if (e17 || e18 || ldo17_mode == 0) {
        b2l_diag_record("B2L MADERA: stage2 abort, codec rails unusable e17=%d e18=%d ldo17_mode=%u ldo18_mode=%u\n",
            e17, e18, ldo17_mode, ldo18_mode);
        b2l_aud_wr(cmu, B2L_MAD_P0_DIV, sv_div);
        b2l_mad_restore_clocks(cmu, sv_gate, ch_gate, sv_qch, ch_qch);
        if (ch_top_bus) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_BUS, sv_top_bus);
        if (ch_top_ip) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_IP, sv_top_ip);
        return;
    }

    uint32_t sv_gpg1_con = b2l_aud_rd(p0, B2L_MAD_PERIC0_GPG1);
    uint32_t sv_gpg1_dat = b2l_aud_rd(p0, B2L_MAD_PERIC0_GPG1 + 0x4);
    uint32_t sv_gpg1_pud = b2l_aud_rd(p0, B2L_MAD_PERIC0_GPG1 + 0x8);
    uint32_t sv_gpg1_drv = b2l_aud_rd(p0, B2L_MAD_PERIC0_GPG1 + 0xc);
    /* Reset gpg1-0 (active low): assert it low as an output while the 1.2 V rail comes up. */
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1 + 0x8, sv_gpg1_pud & ~0xfu);
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1 + 0xc, sv_gpg1_drv & ~0xfu);
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1 + 0x4, sv_gpg1_dat & ~1u);
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1, (sv_gpg1_con & ~0xfu) | 1u);
    IODelay(100);

    if (ldo18_mode != 3u) {
        int ew = b2l_pmic_mfd(B2L_MAD_PMIC_LDO18_CTRL, 2 /* FUNC_UPDATE */,
            B2L_MAD_PMIC_LDO_MODE_ON | (B2L_MAD_PMIC_LDO_MODE_MSK << 8), c18);
        IODelay(5000);   /* regulator-enable-ramp-delay = 5000 us in DT */
        uint32_t cchk[4] = {0};
        int er = b2l_pmic_mfd(B2L_MAD_PMIC_LDO18_CTRL, 0, 0, cchk);
        uint8_t now = (uint8_t)((cchk[1] >> 8) & 0xffu);
        b2l_diag_record("B2L MADERA: stage2 ldo18 enable=%d read=%d now=%02x mode=%u\n",
            ew, er, now, (now >> B2L_MAD_PMIC_LDO_MODE_SH) & 3u);
        if (ew || er || ((now >> B2L_MAD_PMIC_LDO_MODE_SH) & 3u) != 3u) {
            uint32_t cr[4];
            b2l_diag_record("B2L MADERA: stage2 abort, LDO18 did not enable\n");
            if (!ew) (void)b2l_mad_ldo18_restore(sv_ldo18, cr);
            b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1 + 0x8, sv_gpg1_pud);
            b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1 + 0xc, sv_gpg1_drv);
            b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1 + 0x4, sv_gpg1_dat);
            b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1, sv_gpg1_con);
            b2l_aud_wr(cmu, B2L_MAD_P0_DIV, sv_div);
            b2l_mad_restore_clocks(cmu, sv_gate, ch_gate, sv_qch, ch_qch);
            if (ch_top_bus) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_BUS, sv_top_bus);
            if (ch_top_ip) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_IP, sv_top_ip);
            return;
        }
        ldo18_changed = true;
    }

    uint32_t sv_gpp0_con = b2l_aud_rd(p0, B2L_MAD_PERIC0_GPP0);
    uint32_t sv_gpp0_dat = b2l_aud_rd(p0, B2L_MAD_PERIC0_GPP0 + 0x4);
    uint32_t sv_gpp0_pud = b2l_aud_rd(p0, B2L_MAD_PERIC0_GPP0 + 0x8);
    uint32_t sv_gpp0_drv = b2l_aud_rd(p0, B2L_MAD_PERIC0_GPP0 + 0xc);
    uint32_t sv_umode = b2l_aud_rd(usi, B2L_MAD_USI_MODE_OFF);
    uint32_t sv_ch = b2l_aud_rd(spi, B2L_MAD_SPI_CH_CFG), sv_clk = b2l_aud_rd(spi, B2L_MAD_SPI_CLK_CFG);
    uint32_t sv_mode = b2l_aud_rd(spi, B2L_MAD_SPI_MODE_CFG), sv_ss = b2l_aud_rd(spi, B2L_MAD_SPI_SLAVE_SEL);
    uint32_t sv_ie = b2l_aud_rd(spi, B2L_MAD_SPI_INT_EN), sv_pc = b2l_aud_rd(spi, B2L_MAD_SPI_PACKET_CNT);
    uint32_t sv_sw = b2l_aud_rd(spi, B2L_MAD_SPI_SWAP_CFG), sv_fb = b2l_aud_rd(spi, B2L_MAD_SPI_FB_CLK);
    uint32_t sv_ucon = b2l_aud_rd(spi, B2L_MAD_SPI_USI_CON), sv_uopt = b2l_aud_rd(spi, B2L_MAD_SPI_USI_OPTION);

    /* SPI2 pins: gpp0-4/5/6 bus, gpp0-7 auto CS (board sets pull-up on CS), all function 2. */
    b2l_mad_pin(p0, B2L_MAD_PERIC0_GPP0, 4, 2, 0, 0);
    b2l_mad_pin(p0, B2L_MAD_PERIC0_GPP0, 5, 2, 0, 0);
    b2l_mad_pin(p0, B2L_MAD_PERIC0_GPP0, 6, 2, 0, 0);
    b2l_mad_pin(p0, B2L_MAD_PERIC0_GPP0, 7, 2, 3, 0);
    /* Release reset gpg1-0 high after the rail is stable, then wait 2 ms. */
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1 + 0x4, sv_gpg1_dat | 1u);
    IODelay(2000);

    b2l_aud_wr(usi, B2L_MAD_USI_MODE_OFF, 2u);                 /* SPI_SW_CONF */
    IODelay(100);
    /* SPI2 hwinit as the reference driver: USI reset clear, FIFOs reset, byte mode, trail count. */
    b2l_aud_wr(spi, B2L_MAD_SPI_USI_CON, 0);
    b2l_aud_wr(spi, B2L_MAD_SPI_SLAVE_SEL, 1);
    b2l_aud_wr(spi, B2L_MAD_SPI_INT_EN, 0);
    b2l_aud_wr(spi, B2L_MAD_SPI_MODE_CFG, 0);
    b2l_aud_wr(spi, B2L_MAD_SPI_PACKET_CNT, 0);
    b2l_aud_wr(spi, B2L_MAD_SPI_PENDING_CLR, 0x1eu);
    b2l_aud_wr(spi, B2L_MAD_SPI_PENDING_CLR, 0);
    b2l_aud_wr(spi, B2L_MAD_SPI_SWAP_CFG, 0);
    b2l_aud_wr(spi, B2L_MAD_SPI_MODE_CFG, 0x3ffu << 19);
    b2l_mad_spi_flush(spi);

    uint16_t id = 0, rev = 0;
    uint32_t st0 = 0, st1 = 0;
    bool ok0 = b2l_mad_read16(spi, 0x00, &id, &st0);
    bool ok1 = b2l_mad_read16(spi, 0x01, &rev, &st1);
    b2l_diag_record("B2L MADERA: stage2 id=%04x (%s, expect 6371) status=%08x rev=%04x (%s, low8 %02x) status=%08x\n",
        id, ok0 ? "read" : "timeout", st0, rev, ok1 ? "read" : "timeout", (unsigned)(rev & 0xffu), st1);
    if (level >= 3 && ok0) b2l_madera_stage3(spi);
    else if (level >= 3) b2l_diag_record("B2L MADERA: stage3 skipped, ID read failed\n");

    /* Restore in reverse order while the clocks are still running. */
    b2l_aud_wr(spi, B2L_MAD_SPI_CH_CFG, sv_ch);
    b2l_aud_wr(spi, B2L_MAD_SPI_CLK_CFG, sv_clk);
    b2l_aud_wr(spi, B2L_MAD_SPI_MODE_CFG, sv_mode);
    b2l_aud_wr(spi, B2L_MAD_SPI_SLAVE_SEL, sv_ss);
    b2l_aud_wr(spi, B2L_MAD_SPI_INT_EN, sv_ie);
    b2l_aud_wr(spi, B2L_MAD_SPI_PACKET_CNT, sv_pc);
    b2l_aud_wr(spi, B2L_MAD_SPI_SWAP_CFG, sv_sw);
    b2l_aud_wr(spi, B2L_MAD_SPI_FB_CLK, sv_fb);
    b2l_aud_wr(spi, B2L_MAD_SPI_USI_CON, sv_ucon);
    b2l_aud_wr(spi, B2L_MAD_SPI_USI_OPTION, sv_uopt);
    b2l_aud_wr(usi, B2L_MAD_USI_MODE_OFF, sv_umode);
    /* Assert reset low again before removing DCVDD, then restore the 1.2 V rail mode found at entry. */
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1 + 0x4, sv_gpg1_dat & ~1u);
    IODelay(100);
    if (ldo18_changed) {
        uint32_t c18r[4] = {0};
        int lr = b2l_mad_ldo18_restore(sv_ldo18, c18r);
        int rr = b2l_pmic_mfd(B2L_MAD_PMIC_LDO18_CTRL, 0, 0, c18r);
        uint8_t now = (uint8_t)((c18r[1] >> 8) & 0xffu);
        b2l_diag_record("B2L MADERA: stage2 ldo18 restore=%d read=%d now=%02x mode=%u (was %02x mode=%u)\n",
            lr, rr, now, (now >> B2L_MAD_PMIC_LDO_MODE_SH) & 3u, sv_ldo18,
            (sv_ldo18 >> B2L_MAD_PMIC_LDO_MODE_SH) & 3u);
    }
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1 + 0x8, sv_gpg1_pud);
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1 + 0xc, sv_gpg1_drv);
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1 + 0x4, sv_gpg1_dat);
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPG1, sv_gpg1_con);
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPP0 + 0x8, sv_gpp0_pud);
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPP0 + 0xc, sv_gpp0_drv);
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPP0, sv_gpp0_con);
    b2l_aud_wr(p0, B2L_MAD_PERIC0_GPP0 + 0x4, sv_gpp0_dat);
    b2l_aud_wr(cmu, B2L_MAD_P0_DIV, sv_div);
    IODelay(100);
    b2l_mad_restore_clocks(cmu, sv_gate, ch_gate, sv_qch, ch_qch);
    if (ch_top_bus) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_BUS, sv_top_bus);
    if (ch_top_ip) b2l_aud_wr(top, B2L_MAD_TOP_PERIC0_IP, sv_top_ip);
    IODelay(100);
    b2l_diag_record("B2L MADERA: stage2 restored top_bus=%08x top_ip=%08x div=%08x usi_mode=%08x spi_ch=%08x spi_mode=%08x gpp0_con=%08x gpg1_con=%08x gpg1_dat=%02x\n",
        b2l_aud_rd(top, B2L_MAD_TOP_PERIC0_BUS), b2l_aud_rd(top, B2L_MAD_TOP_PERIC0_IP),
        b2l_aud_rd(cmu, B2L_MAD_P0_DIV), b2l_aud_rd(usi, B2L_MAD_USI_MODE_OFF),
        b2l_aud_rd(spi, B2L_MAD_SPI_CH_CFG), b2l_aud_rd(spi, B2L_MAD_SPI_MODE_CFG),
        b2l_aud_rd(p0, B2L_MAD_PERIC0_GPP0), b2l_aud_rd(p0, B2L_MAD_PERIC0_GPG1),
        b2l_aud_rd(p0, B2L_MAD_PERIC0_GPG1 + 0x4));
}

static void b2l_madera_probe(void)
{
    uint32_t level = 1;   /* 1 = read-only audit (default), 2 = ID/revision read, 3 = + jack setup */
    PE_parse_boot_argn("b2l_madera", &level, sizeof(level));
    if (!level) { b2l_diag_record("B2L MADERA: off (b2l_madera=0)\n"); return; }

    volatile uint8_t *top = (volatile uint8_t *)ml_io_map(B2L_MAD_CMU_TOP_PA, 0x3000);
    volatile uint8_t *alive = (volatile uint8_t *)ml_io_map(B2L_SOC_GPIO_ALIVE_PA, 0x1000);
    if (!top || !alive) { b2l_diag_record("B2L MADERA: map failed\n"); return; }

    uint32_t con0 = 0, dat0 = 0, rst_con = 0, rst_dat = 0, irq_con, irq_dat;
    b2l_mad_bank(alive, B2L_MAD_ALIVE_GPA2, "gpa2(codec irq=2)", &irq_con, &irq_dat);

    uint32_t t_bus = b2l_aud_rd(top, B2L_MAD_TOP_PERIC0_BUS);
    uint32_t t_ip = b2l_aud_rd(top, B2L_MAD_TOP_PERIC0_IP);
    b2l_diag_record("B2L MADERA: cmu_top peric0_bus=%08x peric0_ip=%08x\n", t_bus, t_ip);

    uint32_t umode = 0, ucon = 0;
    bool p0_ok = false, regs = false;
    if (b2l_aud_gate_open(t_bus)) {
        volatile uint8_t *cmu = (volatile uint8_t *)ml_io_map(B2L_MAD_CMU_PERIC0_PA, 0x4000);
        if (!cmu) { b2l_diag_record("B2L MADERA: CMU_PERIC0 map failed\n"); return; }
        uint32_t g_gpio = b2l_aud_rd(cmu, B2L_MAD_P0_GPIO_PCLK), q_gpio = b2l_aud_rd(cmu, B2L_MAD_P0_GPIO_QCH);
        uint32_t g_ip = b2l_aud_rd(cmu, B2L_MAD_P0_IPCLK), g_pc = b2l_aud_rd(cmu, B2L_MAD_P0_PCLK);
        uint32_t q_usi = b2l_aud_rd(cmu, B2L_MAD_P0_QCH);
        b2l_diag_record("B2L MADERA: cmu_peric0 gpio_pclk=%08x gpio_qch=%08x usi01 ipclk=%08x pclk=%08x qch=%08x mux=%08x/%08x div=%08x\n",
            g_gpio, q_gpio, g_ip, g_pc, q_usi,
            b2l_aud_rd(cmu, B2L_MAD_P0_MUX), b2l_aud_rd(cmu, B2L_MAD_P0_MUX2), b2l_aud_rd(cmu, B2L_MAD_P0_DIV));
        if (b2l_aud_gate_open(g_gpio) && b2l_aud_qch_open(q_gpio)) {
            volatile uint8_t *p0 = (volatile uint8_t *)ml_io_map(B2L_SOC_GPIO_PERIC0_PA, 0x1000);
            if (p0) {
                p0_ok = true;
                b2l_mad_bank(p0, B2L_MAD_PERIC0_GPP0, "gpp0(spi2 bus=4/5/6 cs=7)", &con0, &dat0);
                b2l_mad_bank(p0, B2L_MAD_PERIC0_GPG1, "gpg1(codec reset=0)", &rst_con, &rst_dat);
            } else {
                b2l_diag_record("B2L MADERA: PERIC0 pinctrl map failed\n");
            }
        } else {
            b2l_diag_record("B2L MADERA: gpio_peric0 gate/qch closed, SPI2/reset pins not read\n");
        }
        regs = b2l_aud_gate_open(t_ip) && b2l_aud_gate_open(g_ip) && b2l_aud_gate_open(g_pc) && b2l_aud_qch_open(q_usi);
    } else {
        b2l_diag_record("B2L MADERA: peric0 bus gate closed, CMU_PERIC0/controller not read\n");
    }
    if (regs) {
        volatile uint8_t *spi = (volatile uint8_t *)ml_io_map(B2L_MAD_SPI2_PA, 0x1000);
        volatile uint8_t *usi = (volatile uint8_t *)ml_io_map(B2L_MAD_USI1_PA, 0x1000);
        if (spi && usi) {
            uint32_t ch = b2l_aud_rd(spi, B2L_MAD_SPI_CH_CFG), clk = b2l_aud_rd(spi, B2L_MAD_SPI_CLK_CFG);
            uint32_t mode = b2l_aud_rd(spi, B2L_MAD_SPI_MODE_CFG), ss = b2l_aud_rd(spi, B2L_MAD_SPI_SLAVE_SEL);
            uint32_t ie = b2l_aud_rd(spi, B2L_MAD_SPI_INT_EN), st = b2l_aud_rd(spi, B2L_MAD_SPI_STATUS);
            uint32_t pc = b2l_aud_rd(spi, B2L_MAD_SPI_PACKET_CNT), sw = b2l_aud_rd(spi, B2L_MAD_SPI_SWAP_CFG);
            uint32_t fb = b2l_aud_rd(spi, B2L_MAD_SPI_FB_CLK);
            umode = b2l_aud_rd(usi, B2L_MAD_USI_MODE_OFF);
            ucon = b2l_aud_rd(spi, B2L_MAD_SPI_USI_CON);
            b2l_diag_record("B2L MADERA: spi2 ch=%08x clk=%08x mode=%08x ss=%08x int=%08x st=%08x pcnt=%08x swap=%08x fb=%08x usi_con=%08x opt=%08x mode_reg=%08x\n",
                ch, clk, mode, ss, ie, st, pc, sw, fb, ucon, b2l_aud_rd(spi, B2L_MAD_SPI_USI_OPTION), umode);
        } else {
            b2l_diag_record("B2L MADERA: spi2/usi map failed\n");
        }
    }
    b2l_diag_record("B2L MADERA: verdict spi2_regs=%d peric0_pins=%d pins gpp0_fn=%u%u%u%u reset=fn%u/%u irq=fn%u/%u usi_mode=%08x (spi=%d) usi_reset=%d\n",
        regs, (int)p0_ok, b2l_aud_pin_fn(con0, 4), b2l_aud_pin_fn(con0, 5), b2l_aud_pin_fn(con0, 6), b2l_aud_pin_fn(con0, 7),
        b2l_aud_pin_fn(rst_con, 0), rst_dat & 1u, b2l_aud_pin_fn(irq_con, 2), (irq_dat >> 2) & 1u,
        umode, (umode & 2u) != 0, (int)(ucon & 1u));
    (void)dat0;
    if (level >= 2) b2l_madera_stage2(top, t_bus, t_ip, level);
    else if (level > 3) b2l_diag_record("B2L MADERA: level %u > 3, only stage 3 exists\n", level);
}
#endif /* B2L_MADERA_H */
