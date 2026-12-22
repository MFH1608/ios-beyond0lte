// SPDX-License-Identifier: BSD-2-Clause
// Minimal device-mapper linear mapping helper for b2l-ios.
//
//   b2l-dm create NAME BACKING_DEVICE SECTORS NODE_PATH [ro|rw]
//   b2l-dm create-hfs NAME BACKING_DEVICE NODE_PATH [ro|rw]
//   b2l-dm remove NAME [NODE_PATH]
//
// create-hfs reads the HFS+/HFSX primary volume header at offset 1024 and maps
// exactly blockSize * totalBlocks bytes. B2L SYSTEM/USERDATA partitions can be
// larger than their HFS+ volume (SYSTEM has a 16 MiB log tail; USERDATA is
// larger than the 32 GiB root), while the Linux hfsplus driver and fsck_hfs
// look for the alternate volume header at the end of the block device. A
// linear mapping of the exact volume size fixes both without touching the
// partition.
//
// The mapping is read-only unless "rw" is explicitly passed. On success the
// block device node is created at NODE_PATH and "NODE_PATH major:minor" is
// printed.
#include <errno.h>
#include <fcntl.h>
#include <linux/dm-ioctl.h>
#include <linux/fs.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/types.h>
#include <unistd.h>

static void set_ver(struct dm_ioctl *d) {
    d->version[0] = 4;   /* DM_VERSION_MAJOR */
    d->version[1] = 37;  /* kernel 4.14 supports up to minor 37 */
    d->version[2] = 0;
}

static int dm_call(int fd, unsigned long cmd, void *buf) {
    int r = ioctl(fd, cmd, buf);
    if (r < 0)
        fprintf(stderr, "b2l-dm: ioctl 0x%lx: %s\n", cmd, strerror(errno));
    return r;
}

static uint32_t be32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int hfs_volume_sectors(const char *dev, uint64_t *sectors) {
    int fd = open(dev, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        fprintf(stderr, "b2l-dm: open %s: %s\n", dev, strerror(errno));
        return -1;
    }
    unsigned char vh[512];
    ssize_t n = pread(fd, vh, sizeof(vh), 1024);
    if (n != (ssize_t)sizeof(vh)) {
        fprintf(stderr, "b2l-dm: cannot read volume header from %s\n", dev);
        close(fd);
        return -1;
    }
    if (!((vh[0] == 'H' && vh[1] == '+' && vh[2] == 0 && vh[3] == 4) ||
          (vh[0] == 'H' && vh[1] == 'X' && vh[2] == 0 && vh[3] == 5))) {
        fprintf(stderr, "b2l-dm: %s has no HFS+/HFSX volume header\n", dev);
        close(fd);
        return -1;
    }
    uint32_t bs = be32(vh + 40);
    uint32_t blocks = be32(vh + 44);
    uint64_t dev_bytes = 0;
    if (ioctl(fd, BLKGETSIZE64, &dev_bytes) < 0) {
        fprintf(stderr, "b2l-dm: BLKGETSIZE64 on %s: %s\n", dev, strerror(errno));
        close(fd);
        return -1;
    }
    close(fd);
    if (bs < 512 || bs > (1u << 20) || (bs & (bs - 1)) != 0 || blocks == 0) {
        fprintf(stderr, "b2l-dm: invalid HFS geometry (blockSize=%u blocks=%u)\n",
                bs, blocks);
        return -1;
    }
    uint64_t volume_bytes = (uint64_t)bs * (uint64_t)blocks;
    if (volume_bytes > dev_bytes || volume_bytes < 2048 ||
        (volume_bytes % 512) != 0) {
        fprintf(stderr,
                "b2l-dm: HFS volume (%llu bytes) does not fit %s (%llu bytes)\n",
                (unsigned long long)volume_bytes, dev,
                (unsigned long long)dev_bytes);
        return -1;
    }
    *sectors = volume_bytes / 512;
    return 0;
}

static int do_create(const char *name, const char *dev, uint64_t sectors,
                     const char *node, int readonly) {
    size_t hdr = sizeof(struct dm_ioctl);
    size_t tgt = sizeof(struct dm_target_spec);
    char params[512];
    int n = snprintf(params, sizeof(params), "%s 0", dev);
    if (n <= 0 || (size_t)n >= sizeof(params)) return 1;
    size_t total = hdr + tgt + (size_t)n + 1;
    char *buf = calloc(1, total);
    if (!buf) return 1;
    int fd = open("/dev/device-mapper", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        perror("b2l-dm: open /dev/device-mapper");
        free(buf);
        return 1;
    }

    struct dm_ioctl *io = (struct dm_ioctl *)buf;
    set_ver(io);
    io->data_size = hdr;
    io->data_start = hdr;
    snprintf(io->name, sizeof(io->name), "%s", name);
    if (dm_call(fd, DM_DEV_CREATE, io) < 0) {
        close(fd);
        free(buf);
        return 1;
    }

    memset(buf, 0, total);
    io = (struct dm_ioctl *)buf;
    set_ver(io);
    io->data_size = total;
    io->data_start = hdr;
    io->target_count = 1;
    io->flags = readonly ? DM_READONLY_FLAG : 0;
    snprintf(io->name, sizeof(io->name), "%s", name);
    struct dm_target_spec *spec = (struct dm_target_spec *)(buf + hdr);
    spec->sector_start = 0;
    spec->length = sectors;
    spec->next = 0;
    snprintf(spec->target_type, sizeof(spec->target_type), "linear");
    memcpy(buf + hdr + tgt, params, (size_t)n + 1);
    if (dm_call(fd, DM_TABLE_LOAD, io) < 0) goto fail;

    memset(buf, 0, hdr);
    io = (struct dm_ioctl *)buf;
    set_ver(io);
    io->data_size = hdr;
    io->data_start = hdr;
    io->flags = 0; /* resume */
    snprintf(io->name, sizeof(io->name), "%s", name);
    if (dm_call(fd, DM_DEV_SUSPEND, io) < 0) goto fail;

    uint64_t v = io->dev;
    unsigned int maj = (unsigned int)((v >> 8) & 0xfff);
    unsigned int min = (unsigned int)((v & 0xff) | ((v >> 12) & 0xfff00));
    unlink(node);
    if (mknod(node, S_IFBLK | 0600, makedev(maj, min)) < 0) {
        perror("b2l-dm: mknod");
        goto fail;
    }
    (void)chmod(node, 0600);
    close(fd);
    free(buf);
    printf("%s %u:%u\n", node, maj, min);
    return 0;

fail:
    close(fd);
    free(buf);
    /* best-effort cleanup */
    fd = open("/dev/device-mapper", O_RDWR | O_CLOEXEC);
    if (fd >= 0) {
        char rm[sizeof(struct dm_ioctl)];
        memset(rm, 0, sizeof(rm));
        struct dm_ioctl *rio = (struct dm_ioctl *)rm;
        set_ver(rio);
        rio->data_size = sizeof(rm);
        rio->data_start = sizeof(rm);
        snprintf(rio->name, sizeof(rio->name), "%s", name);
        (void)ioctl(fd, DM_DEV_REMOVE, rio);
        close(fd);
    }
    return 1;
}

static int do_remove(const char *name, const char *node) {
    char buf[sizeof(struct dm_ioctl)];
    memset(buf, 0, sizeof(buf));
    struct dm_ioctl *io = (struct dm_ioctl *)buf;
    set_ver(io);
    io->data_size = sizeof(buf);
    io->data_start = sizeof(buf);
    snprintf(io->name, sizeof(io->name), "%s", name);
    int fd = open("/dev/device-mapper", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        perror("b2l-dm: open /dev/device-mapper");
        return 1;
    }
    int r = dm_call(fd, DM_DEV_REMOVE, io);
    close(fd);
    if (node && *node) unlink(node);
    return r < 0 ? 1 : 0;
}

static int parse_mode(const char *s) {
    if (!s || !strcmp(s, "ro")) return 1;
    if (!strcmp(s, "rw")) return 0;
    fprintf(stderr, "b2l-dm: mode must be ro or rw\n");
    return -1;
}

int main(int argc, char **argv) {
    if (argc >= 6 && !strcmp(argv[1], "create")) {
        int readonly = parse_mode(argc >= 7 ? argv[6] : NULL);
        if (readonly < 0) return 2;
        char *end = NULL;
        unsigned long long sectors = strtoull(argv[4], &end, 10);
        if (!end || *end || sectors == 0) {
            fprintf(stderr, "b2l-dm: bad sectors\n");
            return 2;
        }
        return do_create(argv[2], argv[3], (uint64_t)sectors, argv[5], readonly);
    }
    if (argc >= 5 && !strcmp(argv[1], "create-hfs")) {
        int readonly = parse_mode(argc >= 6 ? argv[5] : NULL);
        if (readonly < 0) return 2;
        uint64_t sectors = 0;
        if (hfs_volume_sectors(argv[3], &sectors) < 0) return 1;
        return do_create(argv[2], argv[3], sectors, argv[4], readonly);
    }
    if (argc >= 3 && !strcmp(argv[1], "remove")) {
        return do_remove(argv[2], argc >= 4 ? argv[3] : NULL);
    }
    fprintf(stderr,
            "usage: %s create NAME DEVICE SECTORS NODE [ro|rw]\n"
            "       %s create-hfs NAME DEVICE NODE [ro|rw]\n"
            "       %s remove NAME [NODE]\n",
            argv[0], argv[0], argv[0]);
    return 2;
}
