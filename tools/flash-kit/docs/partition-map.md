# Partition map — Galaxy S10e SM-G970F (beyond0lte)

Measured from TWRP root on the live 6 GiB SM-G970F (`docs/device-facts.md`).

## Partitions that can be written to (with this kit)

| Name | Block | Size | Content | Written by |
|-----|------|--------|---------|-----------|
| `boot` | `/dev/block/sda14` | 57,671,680 bytes (55 MiB) | `boot.img`: BootShim + UEFI FD + DTB + XNU trailer | `flash-images.sh` |
| `system` | `/dev/block/sda25` | 5,976,883,200 bytes | Journaled HFS+: native cache `b2l-cache.bin` + 16 MiB journal tail | `flash-images.sh` |
| `userdata` | `/dev/block/sda31` | 119,126,622,208 bytes (~111 GiB) | iOS HFS+ root | `flash-chunked.sh` |

## Partitions to NEVER write

`bota0`, `bota1`, `bota2`, `bota3`, `efs`, `sec_efs`, `cpefs`, `radio`, `keystorage`, `keydata`, `keyrefuge`, `param`, `up_param`, `uh`, `uhcfg`, `steady`, `persistent`, `misc`, `recovery`, `dtb`, `dtbo`, `vbmeta`, `nad_refer`, `dqmdbg`, `cp_debug`, the GPT.

## Read-only inventory (measured)

| Partition | Block | Bytes |
|-----------|-------|------:|
| bota0 / bota1 / bota2 / bota3 | sda1 / sda2 / sda8 / sda24 | 4,718,592 / 7,864,320 / 8,388,608 / 1,507,328 |
| efs / sec_efs / cpefs | sda3 / sda7 / sdd1 | 20,971,520 / 20,971,520 / 6,291,456 |
| param / up_param | sda4 / sda5 | 8,388,608 / 8,388,608 |
| keystorage | sda6 | 524,288 |
| steady / persistent / misc | sda9 / sda18 / sda19 | 4,194,304 / 524,288 / 1,048,576 |
| uh / uhcfg | sda10 / sda11 | 2,097,152 / 4,194,304 |
| dtb / dtbo | sda12 / sda13 | 8,388,608 / 8,388,608 |
| recovery | sda15 | 67,633,152 |
| radio | sda16 | 52,428,800 |
| nad_refer | sda17 | 1,048,576 |
| keyrefuge / keydata | sda20 / sda21 | 16,777,216 / 16,777,216 |
| dqmdbg | sda22 | 16,777,216 |
| vbmeta | sda23 | 65,536 |
| vendor / product / cache / omr | sda26 / sda27 / sda28 / sda29 | 1,153,433,600 / 650,117,120 / 629,145,600 / 52,428,800 |
| cp_debug | sda30 | 5,242,880 |

`backup-partitions.sh` saves the critical read-only partitions (and optionally system/userdata) with SHA-256 verification. Restoring a backup or returning to Android requires Odin with the stock SM-G970F firmware (not tested by this scaffold).
