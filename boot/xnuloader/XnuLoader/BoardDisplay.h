/* SPDX-License-Identifier: BSD-2-Clause */
#ifndef B2L_BOARD_DISPLAY_H
#define B2L_BOARD_DISPLAY_H
/* Board display profile, selected at build time (B2L_FB_LOGICAL=WxH and
 * B2L_DISPLAY_SCALE in scripts/build-efi.sh). build-efi.sh takes the defaults
 * from scripts/b2l_board.py shell: beyond0lte/beyond1lte use the iOS
 * 880x1912 @2x canvas, beyond2lte presents the panel 1:1 at scale 3. A
 * logical size makes the kernel framebuffer present a smaller CPU canvas
 * scaled to the panel; a bare DSC build keeps the 1:1 scale-3 default. */
#include "BoardIdentity.h"
#ifndef B2L_DISPLAY_SCALE
#define B2L_DISPLAY_SCALE 3
#endif
#define B2L_STR2(x) #x
#define B2L_STR(x) B2L_STR2(x)
#if defined(B2L_FB_LOGICAL_W) && defined(B2L_FB_LOGICAL_H) && B2L_FB_LOGICAL_W > 0 && B2L_FB_LOGICAL_H > 0
#define B2L_FB_LOGICAL_ARGS " b2l_fb_lw=" B2L_STR(B2L_FB_LOGICAL_W) " b2l_fb_lh=" B2L_STR(B2L_FB_LOGICAL_H)
#else
#define B2L_FB_LOGICAL_ARGS ""
#endif
#endif
