# Device tree changes for the OrangeFox forks

The device trees are:

- `MFH1608/android_device_samsung_beyond0lte-ios` (branch `fox_12.1`)
- `MFH1608/android_device_samsung_exynos9820-common-ios` (branch `fox_12.1`)

## Required

Only the prebuilt kernel changes: `prebuilt/Image` must be the image built by
`recovery/kernel/build-image.sh` (HFS+/HFSX built in). `dtbo.img` stays as it is.

## Automatically picked up

`recovery/root/` in `device/samsung/beyond0lte` is copied into the recovery
ramdisk by AOSP's `core/Makefile` (`recovery_root_private`), so no
`device.mk`/`PRODUCT_COPY_FILES` change is needed. `TARGET_RECOVERY_DEVICE_DIRS`
already contains the common path, so a `recovery/root` in the common tree would
work too.

## Optional

`twrp.dependencies` currently points at the upstream common tree. If the build
should use the fork, set:

```json
[
  {
    "repository": "MFH1608/android_device_samsung_exynos9820-common-ios",
    "target_path": "device/samsung/exynos9820-common",
    "branch": "fox_12.1"
  }
]
```

`recovery/install-to-devicetree.sh DEVICE_TREE --dependencies` writes that file.

## Not done on purpose

- No HFS+ entry in `recovery.fstab`: the partitions can still be Android
  ext4/f2fs and TWRP would mount/format them by mistake.
- No partition table, `BOARD_*IMAGE_PARTITION_SIZE` or GPT change.
- No APFS support: the B2L root is HFS+/HFSX; APFS is only used on the host to
  read Apple DMGs.