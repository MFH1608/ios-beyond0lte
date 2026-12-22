# Facts measured on the Galaxy S10e SM-G970F (beyond0lte)

Live recovery dump taken 2026-12-20 from the owner's 6 GiB SM-G970F. The raw dump
(DTB, props, cmdline, partition map) is phone-specific and stays outside the
repository; only the filtered memory profile
`platform/s10/memory/beyond0lte-6g-dt.json` is committed. Serial numbers, IMEI and
`androidboot.em.did` are never copied into the repo.

## Identity

| Element | Value |
| --- | --- |
| `ro.boot.em.model` | `SM-G970F` |
| `ro.product.device` | `beyond0lte` |
| `ro.product.model` | `Galaxy S10e` |
| Bootloader | `G970FXXUHHXJ1` |
| Recovery | Android 12 Omni-based recovery, root ADB |
| Live DTB `model` | `Samsung BEYOND0LTE EUR OPEN 25 board based on EXYNOS9820` |
| RAM | 6 GiB SKU (`dram_info=01,07,00,6G`, `sec_debug.lpddr4_size=6`, `MemTotal` 5,548,572 kB) |
| Display | 1080 × 2280, framebuffer `s3cfb.bootloaderfb=0xCA000000`, `lcdtype=18` |
| USB | `dwc3@10c00000` (`10c00000.dwc3`) |

`OEM LOCK`, `KG STATE`, `RMM STATE`: not readable from recovery; check in Download mode.

## Partitions (UFS `sda` / `sdd`)

| Name | Block | Bytes |
| --- | --- | ---: |
| boot | sda14 | 57,671,680 |
| recovery | sda15 | 67,633,152 |
| dtb / dtbo | sda12 / sda13 | 8,388,608 each |
| system | sda25 | 5,976,883,200 |
| userdata | sda31 | 119,126,622,208 |
| efs / sec_efs / cpefs | sda3 / sda7 / sdd1 | 20,971,520 / 20,971,520 / 6,291,456 |
| vbmeta | sda23 | 65,536 |
| radio | sda16 | 52,428,800 |
| keystorage / steady / persistent | sda6 / sda9 / sda18 | 524,288 / 4,194,304 / 524,288 |
| misc / param / up_param | sda19 / sda4 / sda5 | 1,048,576 / 8,388,608 / 8,388,608 |
| uh / uhcfg | sda10 / sda11 | 2,097,152 / 4,194,304 |
| bota0 / bota1 / bota2 / bota3 | sda1 / sda2 / sda8 / sda24 | 4,718,592 / 7,864,320 / 8,388,608 / 1,507,328 |

Only BOOT (`sda14`), SYSTEM (`sda25`) and USERDATA (`sda31`) may be written. The full
read-only inventory is in `tools/flash-kit/docs/partition-map.md`.

## Memory device tree (6 GiB)

Live `/memory*` nodes:

- `0x80000000..0xBAB00000` (low bank)
- `0xC0000000..0xE0000000`
- `0xE1900000..0x100000000`
- `0x880000000..0x900000000` (upper bank 1)
- `0x900000000..0x980000000` (upper bank 2)

Absent DDR gaps kept reserved by the firmware profile: the two low-bank gaps
`0xBAB00000 + 0x5500000` and `0xE0000000 + 0x1900000`, plus the upper 2 GiB
`0x980000000 + 0x80000000` that the 8 GiB external memory map would describe.
The loader ceiling is `B2L_RAM_ALLOW_END=0x97E000000` (top of usable DDR before
`el2_earlymem`); the kernel keeps the S10 8 GiB superset and the loader decides.
Differences against the 8 GiB S10/S10+ DTB evidence:

- no `/memory@980000000` node (6 GiB SKU);
- `camera` reservation `0x99000000 + 0xE400000`;
- `el2_earlymem` `0x97E000000 + 0x2000000`;
- extra `mm_debug` `0x91200000 + 0x1000`.

The 6 GiB profile is committed as `platform/s10/memory/beyond0lte-6g-dt.json` and is
regenerated from a live DTB with `scripts/extract-memory-profile.py`. An 8 GiB S10e
variant must be extracted from its own live DTB; no 8 GiB void-memory profile is
fabricated here.

## Display and touch evidence (live DTB)

Panel node `s6e3fa7_beyond0`:

- resolution `<0x438 0x8e8>` = 1080 × 2280, `timing,v-porch=<0xf 3 1>` → vtotal 2304;
- `dsc_en=0`, `mres_en=1`, DDI phandle `0x31f`;
- panel names `s6e3fa7_beyond0_a3_s0_default`, `..._utype`, `..._preliminary`;
- brightness profile in `platform/s10/kernel/b2l_board_config.h`: normal AOR
  `0x0014..0x08D4`, medium index value `0x04B2` (LineageOS `s6e3fa7_beyond0_a3_s0`
  facts, GPL-2.0 reference only).

Touch node `/hsi2c@104B0000/touchscreen@48`:

- compatible `sec,sec_ts`, reg `0x48`, `sec,irq_gpio=<0x135 0 0>`;
- pinctrl phandles `0x31c` / `0x31d` under `pinctrl@15850000`;
- `sec,max_coords=<0x1000 0x1000>`, `sec,afe_base=<0x205>`;
- `sec,project_name="BEYOND0","G970"`;
- `sec,firmware_name="tsp_sec/y761_beyond0_phole.bin"`;
- regulators `tsp_io` / `tsp_avdd` with `regulator_boot_on`, `sync-reportrate-120="Y"`.

## Comparison with the S10 / S10+ reference

| Point | beyond0lte (S10e) | beyond1lte / beyond2lte |
| --- | --- | --- |
| Model | SM-G970F | SM-G973F / SM-G975F |
| Display | 1080 × 2280, s6e3fa7, vtotal 2304 | 1440 × 3040, s6e3ha9, vtotal 3064 |
| Touch | sec_ts Y761 (`y761_beyond0_phole.bin`) | sec_ts Y771 / Y771 variants |
| RAM default | 6 GiB | 8 GiB |
| userdata | sda31, 119,126,622,208 B | sda34 (S10) / sda31 (S10+) |
| system | sda25, 5,976,883,200 B | sda25, 7,340,032,000 B (S10) |

The UEFI memory map derives from the corrected S10+ overlay with the display
reservation at `0xCA000000` and the S10e framebuffer geometry (1080 × 2280). The
kernel shares CPU/GIC/UFS/WiFi/USB/memory code and selects the board identity and
panel profile at build time (`platform/s10/kernel/b2l_board_config.h`).

## Verified on SM-G970F

- Boots iOS 26.6.2 (23G90) from the phone's own storage to the lock/home screen
  with BOOT-17, the S10e SYSTEM image and the repaired 32 GiB HFSX USERDATA.
- Recovery works with root ADB, device-mapper HFS+/HFSX read-only/write access,
  `fsck.hfsplus`, and guarded read-only log pulling.
- Touch (`B2LInput`, Y761 controller), USB CDC-ACM serial, battery/charging,
  haptics and GPU DVFS report activity in the boot logs.
- Wi-Fi works after restoring the four stock vendor files under `/b2l-wifi`:
  BCM4375 rev 5 with `bcmdhd_sta.bin_b1`, `nvram.txt_CS01_semco_b1`,
  `bcmdhd_clm.blob` and `bcm4375B1_semco.hcd`. Boot-4 shows firmware load,
  CLM status 0, country FR, scans, and a successful WPA2-PSK join (`frames pass`);
  owner confirmed Wi-Fi works ([build 0115](journal/build-0115.md)).
- Bluetooth works: `bt.hcd` (176,645 bytes, 1,261 records) loads, patched
  firmware reports revision `0xad`, H4 transport is published and iOS exchanges
  HCI setup commands; owner confirmed Bluetooth works.

## Unknowns / remaining S10e work

- Display brightness is not linked yet: boot-4 power-mode read returns `0x9e`,
  but the S6E3FA7 ID and AOR reads return only one byte `00`, so the panel thread
  leaves the bootloader brightness alone. `docs/brightness/status.md` tracks this.
- The panel AOR table for s6e3fa7 is derived from the documented range and log
  mapping; on-device tuning may adjust nits endpoints once the slider is linked.
- Touch firmware `y761_beyond0_phole.bin` is referenced by the live DT but is not
  loaded by the kernel or the UEFI touch DXE; the kernel's `B2LInput` writes
  Samsung's GLOVE touch function (`0x69`) by default on the S10e
  (`b2l_touch_glove=0` writes `0x61`), while the UEFI DXE keeps `0x61`.
- Audio: the HAL initializes and the bottom speaker path has activity; earpiece,
  microphone, stereo and amp protection remain unverified.
- The live DTB is not committed: install it locally with
  `scripts/install-live-dtb.py` before building the firmware.
- Raw by-name access to every read-only partition was not re-probed in the live
  dump beyond the verified partition map.
