#pragma once

#define PrintConsole OgcPrintConsole
#define consoleInit ogcConsoleInit
#include <gccore.h>
#undef consoleInit
#undef PrintConsole
#include <ogc/lwp_watchdog.h>
#include <unistd.h>
#include <stdlib.h>

typedef int SceUID;
typedef unsigned SceSize;
typedef unsigned SceUInt;

#define PSP_THREAD_ATTR_USER 0
#define PSP_THREAD_ATTR_VFPU 0
#define PSP_CTRL_MODE_ANALOG 0
#define PSP_CTRL_CROSS PAD_BUTTON_A
#define PSP_CTRL_CIRCLE PAD_BUTTON_B
#define PSP_CTRL_SQUARE PAD_BUTTON_Y
#define PSP_CTRL_TRIANGLE PAD_BUTTON_X
#define PSP_CTRL_START PAD_BUTTON_START
#define PSP_CTRL_SELECT PAD_TRIGGER_Z
#define PSP_CTRL_RTRIGGER PAD_TRIGGER_R
#define PSP_CTRL_LTRIGGER PAD_TRIGGER_L
#define PSP_CTRL_UP PAD_BUTTON_UP
#define PSP_CTRL_DOWN PAD_BUTTON_DOWN
#define PSP_CTRL_LEFT PAD_BUTTON_LEFT
#define PSP_CTRL_RIGHT PAD_BUTTON_RIGHT

typedef struct { u32 Buttons; int Lx, Ly, CStickY; } SceCtrlData;
static inline void sceCtrlSetSamplingCycle(int mode) { (void)mode; PAD_Init(); }
static inline void sceCtrlSetSamplingMode(int mode) { (void)mode; }
static inline void sceCtrlPeekBufferPositive(SceCtrlData *pad, int count)
{
    (void)count;
    // all four controller ports: buttons are merged, the stick pushed
    // furthest wins
    int i, best = 0, best_mag = -1;
    PAD_ScanPads();
    pad->Buttons = 0;
    pad->CStickY = 0;
    for (i = 0; i < PAD_CHANMAX; i++) {
        int x = PAD_StickX(i), y = PAD_StickY(i);
        int mag = x * x + y * y;
        int cstick_y = PAD_SubStickY(i);
        pad->Buttons |= PAD_ButtonsHeld(i);
        if (abs(cstick_y) > abs(pad->CStickY)) pad->CStickY = cstick_y;
        if (mag > best_mag) { best_mag = mag; best = i; }
    }
    pad->Lx = 128 + PAD_StickX(best);
    pad->Ly = 128 - PAD_StickY(best);
}
static inline u64 sceKernelGetSystemTimeWide(void) { return ticks_to_microsecs(gettime()); }
static inline u32 sceKernelGetSystemTimeLow(void) { return sceKernelGetSystemTimeWide(); }
static inline void sceRtcGetCurrentTick(u64 *tick) { *tick = sceKernelGetSystemTimeWide(); }
static inline void sceKernelDelayThread(unsigned usec) { if (usec) usleep(usec); else LWP_YieldThread(); }
static inline int sceKernelGetThreadId(void) { return (int)LWP_GetSelf(); }
static inline void sceKernelExitGame(void) { exit(1); }
static inline void scePowerSetClockFrequency(int a, int b, int c) { (void)a; (void)b; (void)c; }
static inline void pspSdkDisableFPUExceptions(void) {}
static inline void sceKernelDcacheWritebackAll(void) {}
static inline void sceKernelDcacheWritebackInvalidateRange(void *p, unsigned n) { DCFlushRange(p, n); }
static inline void sceDisplayWaitVblankStart(void) { VIDEO_WaitVSync(); }
unsigned sceDisplayGetVcount(void);
static inline void *sceGeEdramGetAddr(void) { return NULL; }

int sceKernelCreateThread(const char *, int (*)(SceSize, void *), int, unsigned, int, void *);
int sceKernelStartThread(int id, unsigned size, const void *arg);
int sceKernelWaitThreadEnd(int id, void *timeout);
void sceKernelDeleteThread(int id);
int sceKernelCreateSema(const char *, int, int, int, void *);
int sceKernelWaitSema(int sem, int count, void *timeout);
int sceKernelPollSema(int sem, int count);
int sceKernelSignalSema(int sem, int count);

#define PSP_AUDIO_VOLUME_MAX 255
#define PSP_AUDIO_NEXT_CHANNEL -1
#define PSP_AUDIO_FORMAT_STEREO 2
int sceAudioChReserve(int channel, int frames, int format);
int sceAudioOutputPannedBlocking(int channel, int left, int right, void *samples);
void sceAudioChRelease(int channel);
void cube_audio_wait_buffer(int channel, void *samples);

enum {
    GU_FIX, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, GU_DST_ALPHA,
    GU_ONE_MINUS_DST_ALPHA, GU_SRC_COLOR, GU_ONE_MINUS_SRC_COLOR,
    GU_DST_COLOR, GU_ONE_MINUS_DST_COLOR
};
enum { GU_ADD, GU_SUBTRACT, GU_REVERSE_SUBTRACT, GU_MIN, GU_MAX };
enum { GU_TEXTURE_2D, GU_BLEND, GU_SCISSOR_TEST, GU_DEPTH_TEST, GU_CULL_FACE };
#define CUBE_DRAW_WIDTH 480
#define CUBE_DRAW_HEIGHT 360

enum { GU_PSM_8888, GU_PSM_4444, GU_PSM_T8 };
enum { GU_TRIANGLES, GU_SPRITES, GU_QUADS };
enum { GU_NEAREST, GU_LINEAR };
enum {
    GU_DIRECT, GU_TFX_MODULATE, GU_TCC_RGBA, GU_CLAMP, GU_SMOOTH,
    GU_COLOR_BUFFER_BIT, GU_TRUE, GU_TEXTURE_32BITF, GU_COLOR_8888,
    GU_VERTEX_32BITF, GU_TRANSFORM_2D
};

void sceGuInit(void);
void sceGuTerm(void);
void sceGuStart(int mode, void *list);
int sceGuCheckList(void);
void *sceGuGetMemory(size_t size);
void sceGuFinish(void);
void sceGuSync(int mode, int what);
void sceGuSwapBuffers(void);
void cube_queue_frame_copy(void);
extern bool cube_opti_layouts;
extern const void *cube_focus_target;
extern const void *cube_hover_target;
void sceGuDisplay(int enabled);
void sceGuEnable(int state);
void sceGuDisable(int state);
void sceGuScissor(int left, int top, int right, int bottom);
void sceGuBlendFunc(int op, int src, int dst, unsigned sf, unsigned df);
void sceGuTexMode(int format, int mip, int a, int swizzled);
void sceGuTexImage(int level, int width, int height, int stride, void *pixels);
void sceGuTexFilter(int min, int mag);
void sceGuDrawArray(int primitive, int format, int count, const void *indices, const void *vertices);

#define sceGuDrawBuffer(...) ((void)0)
#define sceGuDispBuffer(...) ((void)0)
#define sceGuDepthBuffer(...) ((void)0)
#define sceGuDepthMask(...) ((void)0)
#define sceGuOffset(...) ((void)0)
#define sceGuViewport(...) ((void)0)
#define sceGuShadeModel(...) ((void)0)
#define sceGuTexFunc(...) ((void)0)
#define sceGuTexWrap(...) ((void)0)
#define sceGuClutMode(...) ((void)0)
void sceGuClutLoad(int blocks, void *palette);
void cube_invalidate_textures(void);
#define sceGuClearColor(...) ((void)0)
#define sceGuClear(...) ((void)0)

void cube_mount_filesystems(void);
const char *cube_asset_root(void);
const char *cube_sd_game_dir(void);
bool cube_has_sd(void);
void cube_missing_assets(void);
void cube_boot_error(const char *message, const char *detail);
bool cube_exit_requested(void);
