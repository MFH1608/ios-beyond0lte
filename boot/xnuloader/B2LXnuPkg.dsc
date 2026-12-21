# Standalone XNU loader applications for the board's external Samsung UEFI
# (default beyond0lte / Galaxy S10e; B2L_BOARD selects beyond1lte/beyond2lte).
[Defines]
  PLATFORM_NAME                  = B2LXnu
  PLATFORM_GUID                  = E8783571-975C-40DA-847D-2B9AB2598171
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x0001001B
  OUTPUT_DIRECTORY               = Build/B2LXnu
  SUPPORTED_ARCHITECTURES         = AARCH64
  BUILD_TARGETS                  = DEBUG|RELEASE
  SKUID_IDENTIFIER               = DEFAULT
  # Board display profile (boot/xnuloader/XnuLoader/BoardDisplay.h); the defaults present
  # the selected panel 1:1 at scale 3 (S10e 360x760 pt, S10/S10+ 480x1013 pt).
  # scripts/build-efi.sh can override them.
  DEFINE B2L_DISPLAY_SCALE       = 3
  DEFINE B2L_FB_LOGICAL_W        = 0
  DEFINE B2L_FB_LOGICAL_H        = 0
  # Top of usable upper-bank DDR (platform/s10/memory/b2l_ram_ranges.h); the
  # S10e (beyond0lte, 6 GiB) is built with 0x97E000000ULL.
  DEFINE B2L_RAM_ALLOW_END       = 0x9FD800000ULL

[LibraryClasses]
  ArmLib|ArmPkg/Library/ArmLib/ArmBaseLib.inf
  BaseLib|MdePkg/Library/BaseLib/BaseLib.inf
  BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  DebugLib|MdePkg/Library/BaseDebugLibNull/BaseDebugLibNull.inf
  DevicePathLib|MdePkg/Library/UefiDevicePathLib/UefiDevicePathLib.inf
  DxeServicesTableLib|MdePkg/Library/DxeServicesTableLib/DxeServicesTableLib.inf
  IoLib|MdePkg/Library/BaseIoLibIntrinsic/BaseIoLibIntrinsic.inf
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
  PcdLib|MdePkg/Library/BasePcdLibNull/BasePcdLibNull.inf
  PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
  RegisterFilterLib|MdePkg/Library/RegisterFilterLibNull/RegisterFilterLibNull.inf
  StackCheckLib|MdePkg/Library/StackCheckLibNull/StackCheckLibNull.inf
  UefiApplicationEntryPoint|MdePkg/Library/UefiApplicationEntryPoint/UefiApplicationEntryPoint.inf
  UefiBootServicesTableLib|MdePkg/Library/UefiBootServicesTableLib/UefiBootServicesTableLib.inf
  UefiRuntimeServicesTableLib|MdePkg/Library/UefiRuntimeServicesTableLib/UefiRuntimeServicesTableLib.inf
  UefiLib|MdePkg/Library/UefiLib/UefiLib.inf

[Components]
  B2LXnuPkg/XnuLoader/XnuLoader.inf

[BuildOptions]
  *_*_*_CC_FLAGS = -DB2L_DISPLAY_SCALE=$(B2L_DISPLAY_SCALE) -DB2L_FB_LOGICAL_W=$(B2L_FB_LOGICAL_W) -DB2L_FB_LOGICAL_H=$(B2L_FB_LOGICAL_H) -DB2L_RAM_ALLOW_END=$(B2L_RAM_ALLOW_END)
