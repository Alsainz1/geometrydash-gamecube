#include "cube_platform.h"

#include <ogc/audio.h>
#include <ogc/irq.h>
#include <malloc.h>
#include <ogc/semaphore.h>
#include <string.h>

typedef struct {
    int (*entry)(SceSize, void *);
    lwp_t thread;
    unsigned stack_size;
    unsigned priority;
    unsigned arg_size;
    void *arg;
} CubeThread;

static CubeThread threads[8];
static volatile bool reset_requested;

static void on_reset(u32 irq, void *context) { (void)irq; (void)context; reset_requested = true; }
bool cube_exit_requested(void) { return reset_requested; }

static void *thread_start(void *context)
{
    CubeThread *thread = context;
    thread->entry(thread->arg_size, thread->arg);
    return NULL;
}

int sceKernelCreateThread(const char *name, int (*entry)(SceSize, void *), int priority,
                          unsigned stack_size, int attr, void *options)
{
    (void)name;
    (void)attr;
    (void)options;
    for (unsigned i = 0; i < sizeof(threads) / sizeof(threads[0]); i++) {
        if (threads[i].entry)
            continue;
        threads[i] = (CubeThread){ .entry = entry, .priority = priority, .stack_size = stack_size };
        return i;
    }
    return -1;
}

int sceKernelStartThread(int id, unsigned size, const void *arg)
{
    CubeThread *thread = &threads[id];
    if (size) {
        thread->arg = malloc(size);
        if (!thread->arg)
            return -1;
        memcpy(thread->arg, arg, size);
    }
    thread->arg_size = size;
    return LWP_CreateThread(&thread->thread, thread_start, thread, NULL,
                            thread->stack_size, thread->priority);
}

int sceKernelWaitThreadEnd(int id, void *timeout)
{
    (void)timeout;
    return LWP_JoinThread(threads[id].thread, NULL);
}

void sceKernelDeleteThread(int id)
{
    free(threads[id].arg);
    threads[id] = (CubeThread){0};
}

int sceKernelCreateSema(const char *name, int attr, int initial, int max, void *options)
{
    sem_t sem;
    (void)name;
    (void)attr;
    (void)options;
    return LWP_SemInit(&sem, initial, max) < 0 ? -1 : (int)sem;
}

int sceKernelWaitSema(int sem, int count, void *timeout)
{
    (void)count;
    (void)timeout;
    return LWP_SemWait(sem);
}

int sceKernelPollSema(int sem, int count)
{
    u32 value;
    if (LWP_SemGetValue(sem, &value) < 0 || value < (unsigned)count)
        return -1;
    return LWP_SemWait(sem);
}

int sceKernelSignalSema(int sem, int count)
{
    (void)count;
    return LWP_SemPost(sem);
}

static u32 audio_bytes;
static short silence[2048] __attribute__((aligned(32)));
static void *volatile audio_playing;
static void *volatile audio_programmed;
static void *volatile audio_pending;

static void audio_dma_callback(void)
{
    // Hardware has just latched the programmed buffer. Queue the one
    // after it while that block plays.
    audio_playing = audio_programmed;
    audio_programmed = audio_pending ? audio_pending : silence;
    audio_pending = NULL;
    AUDIO_InitDMA((u32)audio_programmed, audio_bytes);
}

int sceAudioChReserve(int channel, int frames, int format)
{
    (void)channel;
    (void)format;
    audio_bytes = frames * 2 * sizeof(short);
    if (!audio_bytes || audio_bytes > sizeof(silence) || audio_bytes % 32)
        return -1;

    AUDIO_Init(NULL);
    AUDIO_SetDSPSampleRate(AI_SAMPLERATE_48KHZ);
    DCFlushRange(silence, audio_bytes);
    audio_playing = audio_programmed = silence;
    audio_pending = NULL;
    AUDIO_RegisterDMACallback(audio_dma_callback);
    AUDIO_InitDMA((u32)silence, audio_bytes);
    AUDIO_StartDMA();
    return 0;
}

void cube_audio_wait_buffer(int channel, void *samples)
{
    (void)channel;
    for (;;) {
        u32 irq = IRQ_Disable();
        bool in_use = samples == audio_playing || samples == audio_programmed || samples == audio_pending;
        IRQ_Restore(irq);
        if (!in_use)
            return;
        usleep(500);
    }
}

int sceAudioOutputPannedBlocking(int channel, int left, int right, void *samples)
{
    (void)channel;
    (void)left;
    (void)right;
    DCFlushRange(samples, audio_bytes);
    while (audio_pending)
        usleep(500);
    u32 irq = IRQ_Disable();
    audio_pending = samples;
    IRQ_Restore(irq);
    return 0;
}

void sceAudioChRelease(int channel)
{
    (void)channel;
    AUDIO_StopDMA();
    AUDIO_RegisterDMACallback(NULL);
    audio_playing = audio_programmed = audio_pending = NULL;
}

void cube_install_reset_handler(void)
{
    SYS_SetResetCallback(on_reset);
}
