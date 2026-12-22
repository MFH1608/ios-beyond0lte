# Build 0115: Wi-Fi and Bluetooth firmware in SYSTEM; both radios work on S10e

## Firmware restored from the stock vendor partition

The boot-3 log showed `/b2l-wifi` missing from SYSTEM, so `B2LWifi` could enumerate the
BCM4375 over PCIe but had no firmware (`fetch fw=0 nvram=0 error=2`), and `B2LBluetooth`
had no `bt.hcd`. The four files were copied read-only from the S10e's stock `vendor`
partition (`sda26`, ext4) into `out/wifi-fw/` (host-only, outside git):

| `/b2l-wifi/` file | Stock vendor source | Size | SHA-256 |
| --- | --- | ---: | --- |
| `fw.bin` | `bcmdhd_sta.bin_b1` | 1,297,036 | `1676f46ce56b96f58dc70de08beaab4ab3362ee6dd751465a8d6a0023c3c54ad` |
| `nvram.txt` | `nvram.txt_CS01_semco_b1` | 12,247 | `7ac8818de6ba3bfb09004dc3b469bc7889a725acd8cde1588b7ac89671b32f08` |
| `clm.blob` | `bcmdhd_clm.blob` | 29,232 | `76d719ae334a841d57792c76c6960e86adcd896ea992c0231abb266ace335d2c` |
| `bt.hcd` | `bcm4375B1_semco.hcd` | 176,645 | `8c8fb286860058b17621678dbdf5b45224036f5ad5eb1133a6b94e0216194bc8` |

The NVRAM variant is the one paired with the B1 firmware on the S10e vendor image; the
EFS MAC OUI (`A8:xx`) did not match the local vendor-prefix list, so the variant was
confirmed by the successful firmware/stations bring-up below. EFS was not modified.

## Offline SYSTEM rebuild and guarded flash

`out/wifi-prep/beyond0lte-system-wifi.img` was created from the working 5,976,883,200-byte
SYSTEM image, with the files added under `/b2l-wifi` and the 16 MiB log tail copied from
the boot-3 region (`1308957ebc61a3c4b58054fd4df5696efee918fac7a57733e17806a808314823`).
Only three 4 MiB HFS blocks changed (offsets 0, 100 MiB, 5588 MiB). `fsck.hfsplus`
reported `B2LSYSTEM appears to be OK` (rc 0).

Image SHA-256: `a934b7153f62fb9d43bcf62557e5ff4eada3ae663bc10d2b4b51eb3464f5f5d0`.

Flashed only SYSTEM (`sda25`) with `tools/host/flash-chunked.sh` (SM-G970F, rooted
recovery, partition size and unmounted guards): 3 of 12 512 MiB chunks were written and
verified, the other 9 already matched. Full-partition readback SHA-256 matched the image
exactly, and the 16 MiB tail matched the boot-3 log region byte-for-byte. GPT, BOOT,
USERDATA and all other partitions were untouched.

## Boot-4: radios verified

Log pulled read-only with `scripts/pull-b2l-log.py` to
`out/logs/ios26-23G90-boot4.log` (epoch 9, 2,499 valid records, 8,094,646 text bytes,
SHA-256 `4fdb21dca0f3d7733d33f351cb2ca754676825e0031ed2f97dc90808e8834a8a`).

**Wi-Fi**
- `fetch clm=29232 conf=0`, `fetch fw=1297036 nvram=12247 error=0`.
- Image written at `0x170000` with 0 readback mismatches; NVRAM 12,247 -> 8,844 bytes.
- BCM4375 rev 5, B1 Network/rsdb firmware `18.41.117`, FWID `01-1b4772fd`.
- CLM loaded: 29,232 bytes, `status=0 clmload_status=0`; country `FR` status 0;
  `roam_off 1` status 0.
- Scans returned results (6 and 4 heard). First WPA2-PSK join failed with error 60;
  the next join completed (`B2L WIFI JOIN: joined, frames pass`) and `en0` obtained the
  SSID/BSSID. Owner confirmed Wi-Fi works.

**Bluetooth**
- `bt.hcd` loaded: 176,645 bytes, 1,261 records, all bytes sent, launch took 17,157 ms;
  `HCI_Reset` after launch status 0.
- Patched firmware runs: revision `0x11110000 -> 0x111100ad`, name
  `BCM4375B1 Beyond E43 Ant0 [Baseline: 0173]`.
- Synthetic BD_ADDR written/read status 0; H4 transport published and `bluetoothd`
  connected; iOS HCI setup commands exchanged. Owner confirmed Bluetooth works.

## Still open: S10e brightness/panel

The panel thread still cannot read the S6E3FA7 DCS values:

- power mode `0x0A` read 1 byte `0x9e` (expected 1 byte);
- ID `0x04` requested 3 bytes returned only 1 byte `00 00 00`;
- AOR `0xB1` requested 2 bytes returned only 1 byte `00 00`.

Therefore `slider not linked (start value unknown)`: the slider does not drive the panel
and the bootloader brightness is kept. Next step is to investigate S6E3FA7 DCS
multi-byte reads / panel unlock sequences and the DSIM read path; see
`docs/brightness/status.md` and `drivers/display/B2LPanel.h`.
