/* SPDX-License-Identifier: BSD-2-Clause */
/* Board identity compiled into XnuLoader. scripts/build-efi.sh regenerates
 * this file in the disposable workspace from scripts/b2l_board.py (B2L_BOARD);
 * the committed copy is the beyond0lte (Galaxy S10e) default. */
#ifndef B2L_BOARD_IDENTITY_H
#define B2L_BOARD_IDENTITY_H
#ifndef B2L_BOARD_NAME
#define B2L_BOARD_NAME "beyond0lte"
#endif
#ifndef B2L_BOARD_MODEL
#define B2L_BOARD_MODEL "SM-G970F"
#endif
#ifndef B2L_BOARD_PRODUCT
#define B2L_BOARD_PRODUCT "Galaxy S10e"
#endif
/* Extra opt-in boot arguments from scripts/build-efi.sh (B2L_EXTRA_BOOT_ARGS,
 * set by the build-boot workflow input extra_boot_args). Empty by default. */
#ifndef B2L_EXTRA_BOOT_ARGS
#define B2L_EXTRA_BOOT_ARGS ""
#endif
#endif
