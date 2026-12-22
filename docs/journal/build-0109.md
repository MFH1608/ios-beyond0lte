# Build 0109: recovery image 0108 verified on the phone

The repacked recovery from build 0108 (sha256
`7118ac83deeb2cf37243fb2a3435f234ebf181f9828c8b8776a74efed561fcec`) was
flashed to the phone and tested from the TWRP terminal. No partitions were
written during the test.

## `b2l-ios status`

```
== B2L iOS recovery status
model:      SM-G970F
bootloader: G970FXXUHHXJ1
root:       0
hfsplus:    kernel
boot:       /dev/block/sda14 57671680 bytes, Android boot image, unmounted
system:     /dev/block/sda25 5976883200 bytes, ext4 (Android), unmounted
userdata:   /dev/block/sda31 119126622208 bytes, ext4 (Android), mounted
fsck.hfsplus: /sbin/fsck.hfsplus
mkfs.hfsplus: /sbin/mkfs.hfsplus
```

This confirms the fixed `xxd`-based magic detection works: `boot` is an
Android boot image, and `system`/`userdata` are still Android ext4.

## Guards

```
b2l-ios fsck system    -> error: system is ext4 (Android), not HFS+/HFSX
b2l-ios fsck userdata  -> error: userdata is ext4 (Android), not HFS+/HFSX
b2l-ios mount system   -> error: system is ext4 (Android), not HFS+/HFSX
```

The filesystem guard refuses to fsck or mount the Android volumes, as intended.

## ADB

Phone-side USB is healthy (`adbd` running, UDC `10c00000.dwc3`,
`sys.usb.state=mtp,adb`), but the host still sees no Samsung device, so the
phone was not connected through a working data cable/port to this host. This
does not block recovery-side testing; use a data cable for `adb`/host flashing.

## Next

1. Start the 23G90 IPSW download (10.6 GiB) and decrypt the DMGs with
   `tools/host/linux/prepare-ipsw.sh`.
2. As root, build the USERDATA HFSX image and the SYSTEM HFS+ image.
3. Flash SYSTEM and USERDATA with the guarded tooling (or `b2l-ios flash` from
   external storage), keeping the recovery and BOOT partitions as they are.
4. Verify `b2l-ios status` shows `HFS+` for SYSTEM and `HFSX (case-sensitive)`
   for USERDATA, then run read-only `fsck`/`mount` before booting.