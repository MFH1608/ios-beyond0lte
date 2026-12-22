# Build 0114: iOS boot 2 log, USB/touch verification, USERDATA hardlink repair

## Recovery checks after the boot-17 test

- Pulled the SYSTEM persistent log read-only from recovery:
  `out/logs/ios26-23G90-boot2.log` (10,002,705 bytes, epoch 7, 3188 valid
  records, 77 producer drops, `device_writes: false`).
- Touch: `B2L INPUT PERF` showed `invalid=0`, `transfer_failures=0`,
  `max_work_us` about 2.1–2.5 ms and active gaps about 10–18 ms.
- USB: complete enumeration (setups 1–12), high-speed CDC ACM configured;
  the host sent `SET_LINE_CODING` and exposed `/dev/ttyACM0` (`1209:0001`).
- The 12 `B2L CRASH` entries are shutdown-only: they follow
  `System shutdown initiated by: SpringBoard[27]` and use SIGKILL/SIGTERM
  statuses, not runtime faults.
- `b2l-ios fsck system`: OK, rc 0.

## USERDATA hardlink repair (explicit approval, no backup)

`b2l-ios fsck userdata` still reported `Incorrect number of file hard links`
(rc 8). Debug output showed the first failing inode, 475854 (`.HFS+ Private
Data/iNode...`), with `hl_firstLinkID=0`. The original 32 GiB image had been
clean; iOS writes left pre-Leopard-style hardlink inodes with flags `0x2`
instead of `0x22` and empty chain pointers.

With explicit user approval to repair without a backup, ran:

```sh
B2L_CONFIRM_REPAIR=yes b2l-ios fsck userdata repair
```

`fsck_hfs` repaired flags and chain links for 115 file hardlink chains
(230 hardlink flag fixes, 29 inode flag fixes, 115 first/next/previous link
fixes) and rechecked the volume:

```
** The volume B2LIOSROOT was repaired successfully.
repair_rc=0
```

Post-repair verification (all read-only):

- `b2l-ios fsck userdata`: `The volume B2LIOSROOT appears to be OK.` (rc 0).
- `b2l-ios mount userdata` / `umount userdata`: root lists the iOS tree;
  `/Applications` has 259 entries.
- No `/tmp/b2l-dm-*` node, dm device or B2L mount remained.

The user confirmed steps 1–2 (iOS touch and USB host-side) were verified
before the repair.

## Boot test after repair

The phone booted iOS again and returned to recovery. Pulled
`out/logs/ios26-23G90-boot3.log` read-only (epoch 8, 2484 valid records,
8,096,577 text bytes) and rechecked both volumes read-only:

- `b2l-ios fsck userdata`: `The volume B2LIOSROOT appears to be OK.` (rc 0);
  the hardlink warning did not return after this boot.
- `b2l-ios fsck system`: OK, rc 0.
- Touch: `invalid=0`, `transfer_failures=0`, `max_work_us` about 2.1–5.6 ms.
- USB: high-speed CDC ACM configured and host `SET_LINE_CODING` received.
- 11 `B2L CRASH` entries were shutdown-only after
  `System shutdown initiated by: SpringBoard[27]`.
- No dm node, dm device or B2L mount remained.
