#include "cube_platform.h"

#include <errno.h>
#include <fat.h>
#include <fcntl.h>
#include <limits.h>
#include <malloc.h>
#include <ogc/mutex.h>
#ifdef HW_RVL
#include <sdcard/wiisd_io.h>
#else
#include <ogc/exi.h>
#include <sdcard/card_cmn.h>
#include <sdcard/card_io.h>
#include <sdcard/gcsd.h>
#include <unistd.h>
#endif
#include <stdio.h>
#include <string.h>
#include <sys/iosupport.h>

#define DISC_CACHE_SIZE 32768
#define DI_STATUS 0
#define DI_COMMAND 2
#define DI_OFFSET 3
#define DI_LENGTH 4
#define DI_DMA_ADDRESS 5
#define DI_DMA_LENGTH 6
#define DI_CONTROL 7
#define DI_ERROR 0x04
#define DI_CLEAR_INTERRUPTS 0x54
#define DI_START 0x01
#define DI_DMA 0x02

typedef struct {
    u32 type_and_name;
    u32 offset;
    u32 size;
} DiscEntry;

typedef struct {
    unsigned char *cache;
    u32 cache_offset;
    u32 offset;
    u32 size;
    off_t position;
} DiscFile;

static mutex_t disc_lock;
static bool disc_timed_out;
static unsigned char dma_buffer[DISC_CACHE_SIZE] __attribute__((aligned(32)));
static const DiscEntry *fst;
static const char *fst_names;
static const char *asset_root;
static bool sd_mounted;
static bool sd_detected;

#ifdef HW_RVL
static const DISC_INTERFACE *const sd_adapters[] = { &__io_wiisd };
#else
static const DISC_INTERFACE *const sd_adapters[] = {
    &__io_gcsda, &__io_gcsdb, &__io_gcsd2
};
static const char *const gc_sd_slots[] = { "Slot A", "Slot B", "Serial Port 2" };
static const char *gc_sd_status[sizeof(sd_adapters) / sizeof(sd_adapters[0])];
static int sd_slow_start_channel = -1;

s32 __real_EXI_Select(s32 channel, s32 device, s32 speed);
s32 __real_EXI_SelectSD(s32 channel, s32 device, s32 speed);

s32 __wrap_EXI_Select(s32 channel, s32 device, s32 speed)
{
    if (channel == sd_slow_start_channel && device == EXI_DEVICE_0)
        speed = EXI_SPEED1MHZ;
    return __real_EXI_Select(channel, device, speed);
}

s32 __wrap_EXI_SelectSD(s32 channel, s32 device, s32 speed)
{
    if (channel == sd_slow_start_channel && device == EXI_DEVICE_0)
        speed = EXI_SPEED1MHZ;
    return __real_EXI_SelectSD(channel, device, speed);
}

static s32 start_gamecube_sd_slowly(unsigned slot)
{
    // The stock driver selects 16 MHz even while resetting the card.
    sd_slow_start_channel = (int)slot;
    s32 result = sdgecko_preIO(slot);
    sd_slow_start_channel = -1;
    if (result == CARDIO_ERROR_READY)
        sdgecko_setSpeed(slot, EXI_SPEED4MHZ);
    return result;
}

static bool mount_gamecube_sd(unsigned slot)
{
    const DISC_INTERFACE *adapter = sd_adapters[slot];
    // ProbeEx returns zero while a newly observed memory-card slot settles.
    // The SD driver's first ID read otherwise treats this as no card.
    if (slot < EXI_CHANNEL_2) {
        for (unsigned attempt = 0; attempt < 40 && EXI_ProbeEx(slot) == 0; attempt++)
            usleep(10000);
    }
    return fatMountSimple("sd", adapter) ||
           (start_gamecube_sd_slowly(slot) == CARDIO_ERROR_READY &&
            fatMountSimple("sd", adapter));
}
#endif

void cube_install_reset_handler(void);

static const DiscEntry *lookup(const char *path)
{
    const char *part = strchr(path, ':');
    part = part ? part + 1 : path;
    u32 index = 0;

    while (*part) {
        if (*part == '/') {
            part++;
            continue;
        }
        if (!(fst[index].type_and_name >> 24))
            return NULL;

        size_t length = strcspn(part, "/");
        u32 child = index + 1;
        for (; child < fst[index].size; ) {
            const DiscEntry *entry = &fst[child];
            const char *name = fst_names + (entry->type_and_name & 0xffffff);
            if (strlen(name) == length && !strncasecmp(part, name, length))
                break;
            child = entry->type_and_name >> 24 ? entry->size : child + 1;
        }
        if (child >= fst[index].size)
            return NULL;
        index = child;
        part += length;
    }
    return &fst[index];
}

static int disc_open(struct _reent *r, void *context, const char *path, int flags, int mode)
{
    DiscFile *file = context;
    (void)mode;
    if (flags & (O_WRONLY | O_RDWR | O_CREAT | O_TRUNC)) {
        r->_errno = EROFS;
        return -1;
    }

    const DiscEntry *entry = lookup(path);
    if (!entry || entry->type_and_name >> 24) {
        r->_errno = entry ? EISDIR : ENOENT;
        return -1;
    }

    memset(file, 0, sizeof(*file));
    file->cache = memalign(32, DISC_CACHE_SIZE);
    if (!file->cache) {
        r->_errno = ENOMEM;
        return -1;
    }
    file->cache_offset = UINT32_MAX;
    file->offset = entry->offset;
    file->size = entry->size;
    return 0;
}

static int disc_close(struct _reent *r, void *context)
{
    (void)r;
    DiscFile *file = context;
    free(file->cache);
    return 0;
}

// The apploader has already booted this disc. Read from the GameCube DI
// directly so libogc does not try to mount or reset the active disc.
static bool read_disc_sector(void *buffer, u32 offset)
{
    volatile u32 *const di = (volatile u32 *)0xcc006000;
    LWP_MutexLock(disc_lock);
    if (disc_timed_out) {
        LWP_MutexUnlock(disc_lock);
        return false;
    }
    DCInvalidateRange(dma_buffer, DISC_CACHE_SIZE);
    di[DI_STATUS] = DI_CLEAR_INTERRUPTS;
    di[DI_COMMAND] = 0xa8000000;
    di[DI_OFFSET] = offset >> 2;
    di[DI_LENGTH] = DISC_CACHE_SIZE;
    di[DI_DMA_ADDRESS] = (u32)MEM_K0_TO_PHYSICAL(dma_buffer);
    di[DI_DMA_LENGTH] = DISC_CACHE_SIZE;
    di[DI_CONTROL] = DI_DMA | DI_START;

    const u64 deadline = gettime() + secs_to_ticks(2);
    while ((di[DI_CONTROL] & DI_START) && gettime() < deadline)
        usleep(100);
    disc_timed_out = (di[DI_CONTROL] & DI_START) != 0;
    bool ok = !disc_timed_out && !(di[DI_STATUS] & DI_ERROR);
    if (ok)
        memcpy(buffer, dma_buffer, DISC_CACHE_SIZE);
    LWP_MutexUnlock(disc_lock);
    return ok;
}

static ssize_t disc_read(struct _reent *r, void *context, char *data, size_t length)
{
    DiscFile *file = context;
    if (file->position >= file->size)
        return 0;
    if (length > file->size - file->position)
        length = file->size - file->position;

    size_t copied = 0;
    while (copied < length) {
        u32 address = file->offset + file->position;
        u32 sector = address & ~(DISC_CACHE_SIZE - 1);
        unsigned start = address - sector;
        size_t count = DISC_CACHE_SIZE - start;
        if (file->cache_offset != sector) {
            if (!read_disc_sector(file->cache, sector)) {
                r->_errno = EIO;
                return copied ? (ssize_t)copied : -1;
            }
            file->cache_offset = sector;
        }
        if (count > length - copied)
            count = length - copied;
        memcpy(data + copied, file->cache + start, count);
        file->position += count;
        copied += count;
    }
    return copied;
}

static off_t disc_seek(struct _reent *r, void *context, off_t offset, int whence)
{
    DiscFile *file = context;
    switch (whence) {
    case SEEK_SET: break;
    case SEEK_CUR: offset += file->position; break;
    case SEEK_END: offset += file->size; break;
    default: offset = -1; break;
    }
    if (offset < 0) {
        r->_errno = EINVAL;
        return -1;
    }
    return file->position = offset;
}

static int fill_stat(struct stat *st, u32 size, bool directory)
{
    memset(st, 0, sizeof(*st));
    st->st_mode = directory ? S_IFDIR | 0555 : S_IFREG | 0444;
    st->st_size = size;
    st->st_blksize = DISC_CACHE_SIZE;
    st->st_nlink = 1;
    return 0;
}

static int disc_fstat(struct _reent *r, void *context, struct stat *st)
{
    (void)r;
    return fill_stat(st, ((DiscFile *)context)->size, false);
}

static int disc_stat(struct _reent *r, const char *path, struct stat *st)
{
    const DiscEntry *entry = lookup(path);
    if (!entry) {
        r->_errno = ENOENT;
        return -1;
    }
    return fill_stat(st, entry->size, entry->type_and_name >> 24);
}

typedef struct {
    u32 first, next, end;
} DiscDir;

static DIR_ITER *disc_diropen(struct _reent *r, DIR_ITER *dir, const char *path)
{
    const DiscEntry *entry = lookup(path);
    if (!entry || !(entry->type_and_name >> 24)) {
        r->_errno = entry ? ENOTDIR : ENOENT;
        return NULL;
    }
    DiscDir *state = dir->dirStruct;
    state->first = state->next = entry - fst + 1;
    state->end = entry->size;
    return dir;
}

static int disc_dirreset(struct _reent *r, DIR_ITER *dir)
{
    (void)r;
    DiscDir *state = dir->dirStruct;
    state->next = state->first;
    return 0;
}

static int disc_dirnext(struct _reent *r, DIR_ITER *dir, char *name, struct stat *st)
{
    DiscDir *state = dir->dirStruct;
    if (state->next >= state->end) {
        r->_errno = ENOENT;
        return -1;
    }
    const DiscEntry *entry = &fst[state->next];
    bool directory = entry->type_and_name >> 24;
    snprintf(name, NAME_MAX + 1, "%s", fst_names + (entry->type_and_name & 0xffffff));
    state->next = directory ? entry->size : state->next + 1;
    return fill_stat(st, directory ? 0 : entry->size, directory);
}

static int disc_dirclose(struct _reent *r, DIR_ITER *dir)
{
    (void)r;
    (void)dir;
    return 0;
}

static const devoptab_t disc_device = {
    .name = "gcdvd",
    .structSize = sizeof(DiscFile),
    .open_r = disc_open,
    .close_r = disc_close,
    .read_r = disc_read,
    .seek_r = disc_seek,
    .stat_r = disc_stat,
    .fstat_r = disc_fstat,
    .dirStateSize = sizeof(DiscDir),
    .diropen_r = disc_diropen,
    .dirreset_r = disc_dirreset,
    .dirnext_r = disc_dirnext,
    .dirclose_r = disc_dirclose,
};

void cube_mount_filesystems(void)
{
    cube_install_reset_handler();
#ifndef HW_RVL
    const DISC_INTERFACE *first_card = NULL;
#endif

    for (unsigned i = 0; i < sizeof(sd_adapters) / sizeof(sd_adapters[0]); i++) {
#ifdef HW_RVL
        if (!fatMountSimple("sd", sd_adapters[i]))
#else
        if (!mount_gamecube_sd(i))
#endif
            continue;
        sd_detected = true;
#ifndef HW_RVL
        gc_sd_status[i] = "mounted, ui.psheet missing";
        if (!first_card)
            first_card = sd_adapters[i];
#endif

        // Swiss users keep homebrew in /apps/<name>/; older guides put the
        // game straight in /gdgc/. Saves and custom levels go wherever it is.
        static const char *const sd_game_dirs[] = { "sd:/apps/gdgc", "sd:/gdgc" };
        for (unsigned d = 0; d < sizeof(sd_game_dirs) / sizeof(sd_game_dirs[0]); d++) {
            char marker[64];
            struct stat st;
            snprintf(marker, sizeof(marker), "%s/romfs/gfx/ui.psheet", sd_game_dirs[d]);
            if (stat(marker, &st) == 0 && S_ISREG(st.st_mode)) {
                sd_mounted = true;
                asset_root = sd_game_dirs[d];
                return;
            }
        }

        fatUnmount("sd:");
    }

#ifndef HW_RVL
    // The disc fallback belongs to the bundled apploader. A DOL launched by
    // a homebrew loader can inherit low-memory disc information for another game.
    const u32 *boot_info = (const u32 *)0x80000000;
    if (boot_info[0] != 0x47444845 || boot_info[14] != 0x817f0000 ||
        boot_info[15] < sizeof(DiscEntry) || boot_info[15] > 0x10000)
        return;

    fst = (const DiscEntry *)boot_info[14];
    if (fst[0].type_and_name != 0x01000000 ||
        fst[0].size < 2 || fst[0].size > boot_info[15] / sizeof(DiscEntry))
        return;
    fst_names = (const char *)(fst + fst[0].size);
    if (lookup("/gdgc/romfs") && LWP_MutexInit(&disc_lock, false) == 0 &&
        AddDevice(&disc_device) >= 0) {
        asset_root = "gcdvd:/gdgc";
        if (first_card)
            sd_mounted = fatMountSimple("sd", first_card);
    }
#endif
}

const char *cube_asset_root(void) { return asset_root; }

const char *cube_sd_game_dir(void)
{
    // Booted from disc with an SD card for saves: they stay in sd:/gdgc.
    return asset_root && !strncmp(asset_root, "sd:", 3) ? asset_root : "sd:/gdgc";
}
bool cube_has_sd(void) { return sd_mounted; }

void cube_boot_error(const char *message, const char *detail)
{
    VIDEO_Init();
    GXRModeObj *mode = VIDEO_GetPreferredMode(NULL);
    void *fb = VIDEO_GetCurrentFramebuffer();
    if (!fb) {
        void *buffer = SYS_AllocateFramebuffer(mode);
        if (!buffer)
            return;
        fb = MEM_K0_TO_K1(buffer);
    }
    VIDEO_Configure(mode);
    VIDEO_ClearFrameBuffer(mode, fb, COLOR_BLACK);
    VIDEO_SetNextFramebuffer(fb);
    VIDEO_SetBlack(false);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    CON_Init(fb, 20, 20, mode->fbWidth - 40, mode->xfbHeight - 40, mode->fbWidth * VI_DISPLAY_PIX_SZ);
    puts("Geometry Dash for GameCube");
    puts("");
    puts(message);
    if (detail)
        puts(detail);
    puts("");
    puts("Press Start to exit.");
    fflush(stdout);
    PAD_Init();
    do {
        VIDEO_WaitVSync();
        PAD_ScanPads();
    } while (!((PAD_ButtonsDown(0) | PAD_ButtonsDown(1) | PAD_ButtonsDown(2) | PAD_ButtonsDown(3)) & PAD_BUTTON_START) && !cube_exit_requested());
}

void cube_missing_assets(void)
{
#ifdef HW_RVL
    cube_boot_error(sd_detected ? "Virtual SD card found, but the game assets are missing."
                               : "Could not mount the Wii virtual SD card.",
                    "Insert the Wii SD card in Dolphin and put gdgc at its root.");
#else
    char detail[240];
    char init_errors[sizeof(sd_adapters) / sizeof(sd_adapters[0])][48];
    unsigned char sector[512] __attribute__((aligned(32)));
    for (unsigned i = 0; i < sizeof(sd_adapters) / sizeof(sd_adapters[0]); i++) {
        if (gc_sd_status[i])
            continue;
        const DISC_INTERFACE *adapter = sd_adapters[i];
        s32 result = start_gamecube_sd_slowly(i);
        if (result != CARDIO_ERROR_READY) {
            u32 id = 0;
            if (EXI_GetID(i, EXI_DEVICE_0, &id))
                snprintf(init_errors[i], sizeof(init_errors[i]), "SD init %ld, EXI ID %08lx",
                         (long)result, (unsigned long)id);
            else
                snprintf(init_errors[i], sizeof(init_errors[i]), "SD init %ld, EXI ID unavailable",
                         (long)result);
            gc_sd_status[i] = init_errors[i];
            continue;
        }
        gc_sd_status[i] = adapter->readSectors(0, 1, sector)
            ? "sector 0 readable, FAT mount failed"
            : "initialized, sector 0 read failed";
        adapter->shutdown();
    }
    snprintf(detail, sizeof(detail), "%s: %s\n%s: %s\n%s: %s",
             gc_sd_slots[0], gc_sd_status[0], gc_sd_slots[1], gc_sd_status[1],
             gc_sd_slots[2], gc_sd_status[2]);
    cube_boot_error(sd_detected ? "SD card found, but the game assets are missing."
                               : "Could not mount a FAT32 GameCube SD card.",
                    detail);
#endif
}
