# Device tree changes for the OrangeFox forks

The device trees are:

- `MFH1608/android_device_samsung_beyond0lte-ios` (branch `fox_12.1`)
- `MFH1608/android_device_samsung_exynos9820-common-ios` (branch `fox_12.1`)

## Required

Only the prebuilt kernel changes: `prebuilt/Image` must be the image built by
`recovery/kernel/build-image.sh` (HFS+/HFSX built in). `dtbo.img` stays as it is.

## Automatically picked up

`recovery/root/` in `device/samsung/beyond0lte` is copied into the recovery
ramdisk by AOSP's `core/Makefile` only if that path is listed in
`TARGET_RECOVERY_DEVICE_DIRS`. The common `BoardConfigCommon.mk` lists only
`$(COMMON_PATH)`, so `device/samsung/beyond0lte/BoardConfig.mk` must contain:

```make
TARGET_RECOVERY_DEVICE_DIRS += $(DEVICE_PATH)
```

Without it the build silently ignores `recovery/root/sbin/{b2l-ios,b2l-dm,mkfs.hfsplus,fsck.hfsplus}`.

The copy also loses executable bits: the files land in the ramdisk as `0644`.
`BoardConfig.mk` therefore also needs a prepare hook, which runs after the copy
and before `mkbootfs`:

```make
BOARD_RECOVERY_IMAGE_PREPARE += \
    for f in b2l-ios mkfs.hfsplus fsck.hfsplus b2l-dm; do \
        if [ -f $(TARGET_RECOVERY_ROOT_OUT)/sbin/$$f ]; then \
            chmod 0755 $(TARGET_RECOVERY_ROOT_OUT)/sbin/$$f; \
        fi; \
    done;
```

`recovery/install-to-devicetree.sh` adds both blocks if they are missing (or
updates an older hook to include `b2l-dm`). A
`recovery/root` in the common tree is copied as well.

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