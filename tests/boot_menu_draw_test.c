/* Renders the boot menu screen on the host. With an argument, also writes it as a PPM for a look. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../boot/xnuloader/XnuLoader/BootMenu.h"
#include "../boot/xnuloader/XnuLoader/BootMenuDraw.h"

int main(int argc, char **argv)
{
    enum { W = 1440, H = 3040, STRIDE = 1472 };
    uint32_t *px = calloc((size_t)STRIDE * H + 1, 4);
    px[(size_t)STRIDE * H] = 0xdeadbeef;    /* guard after the last row */
    struct b2l_menu_view v = { B2L_MENU_BOOT, 4, 5, NULL,
        "The last boot failed (see the previous message). Automatic boot is off until you choose.", NULL };
    b2l_menu_render(px, STRIDE, W, H, &v);
    assert(px[(size_t)STRIDE * H] == 0xdeadbeef);
    assert(px[W] == 0 && px[STRIDE - 1] == 0);  /* padding past the width is untouched */
    unsigned accent = 0;
    for (size_t i = 0; i < (size_t)STRIDE * H; i++) accent += px[i] == 0x0a84ff;
    assert(accent > 100000);                    /* selected card drawn */
    for (unsigned sel = 0; sel < B2L_MENU_COUNT; sel++) {   /* every state, and a tiny screen, stays in bounds */
        struct b2l_menu_view o = { sel, 0, 5, sel == 3 ? "Rebooting..." : NULL, NULL, NULL };
        b2l_menu_render(px, STRIDE, W, H, &o);
        b2l_menu_render(px, 100, 100, 100, &o);
    }
    b2l_menu_render(px, STRIDE, W, H, &v);
    if (argc > 1) {
        FILE *f = fopen(argv[1], "wb");
        fprintf(f, "P6 %d %d 255\n", W, H);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                uint32_t p = px[(size_t)y * STRIDE + x];
                fputc(p >> 16 & 255, f); fputc(p >> 8 & 255, f); fputc(p & 255, f);
            }
        fclose(f);
    }
    /* S10e panel: compact layout must stay in bounds and draw the selected card. */
    {
        enum { W2 = 1080, H2 = 2280, STRIDE2 = 1088 };
        uint32_t *p2 = calloc((size_t)STRIDE2 * H2 + 1, 4);
        p2[(size_t)STRIDE2 * H2] = 0xdeadbeef;
        b2l_menu_render(p2, STRIDE2, W2, H2, &v);
        assert(p2[(size_t)STRIDE2 * H2] == 0xdeadbeef);
        unsigned accent2 = 0;
        for (size_t i = 0; i < (size_t)STRIDE2 * H2; i++) accent2 += p2[i] == 0x0a84ff;
        assert(accent2 > 50000);
        /* The touchscreen diagnostic appears only when the loader has something to report, and must
         * lie above the key hints inside the panel. */
        {
            struct b2l_menu_view clean = { B2L_MENU_BOOT, 0, 0, NULL, NULL, NULL };
            struct b2l_menu_view broken = { B2L_MENU_BOOT, 0, 0, NULL, NULL,
                "touch: init 2 probe 2 poll 2 dev 0000000000\nfs1 1f0ff00 fs2 30003e0 int 0 err 0 fail 4" };
            uint32_t *q = calloc((size_t)STRIDE2 * H2 + 1, 4);
            unsigned diff = 0;
            assert(q);
            b2l_menu_render(p2, STRIDE2, W2, H2, &clean);
            b2l_menu_render(q, STRIDE2, W2, H2, &broken);
            for (size_t i = 0; i < (size_t)STRIDE2 * H2; i++) diff += p2[i] != q[i];
            assert(diff > 200);
            free(q);
        }
        free(p2);
    }
    /* Touch hit-test follows the same card geometry as the renderer. */
    assert(b2l_menu_hit_test(W, H, 720, 900) == 0);
    assert(b2l_menu_hit_test(W, H, 720, 1150) == 1);
    assert(b2l_menu_hit_test(W, H, 50, 900) == -1);
    assert(b2l_menu_hit_test(W, H, 720, 1010) == -1);   /* gap between cards */
    assert(b2l_menu_hit_test(1080, 2280, 100, 430) == 0);
    assert(b2l_menu_hit_test(1080, 2280, 540, 1300) == 5);
    assert(b2l_menu_hit_test(1080, 2280, 540, 2280) == -1);
    assert(b2l_menu_hit_test(1080, 2280, 540, 1400) == -1);   /* below the last card */
    free(px);
    puts("boot_menu_draw_test: ok");
    return 0;
}
