#include "cube_platform.h"

#include <malloc.h>
#include <ogc/irq.h>
#include <stdint.h>

#define FIFO_SIZE (256 * 1024)
#define XFB_COUNT 3

typedef struct {
    float u, v;
    u32 color;
    float x, y, z;
} Vertex;

static GXRModeObj *video_mode;
static void *framebuffers[XFB_COUNT];
static void *fifo;
static unsigned frame;
static bool frame_copy_pending;
static unsigned char *scratch;
static size_t scratch_used;
static GXTexObj texture;
static float tex_u_scale = 1, tex_v_scale = 1;
static int tex_format;
static bool textured;
static int tev_textured = -1;
static bool texture_cache_dirty;
static const void *palettes[16];
static unsigned palette_slot, next_palette_slot;
static volatile u32 retrace_count;

static void on_retrace(u32 count) { retrace_count = count; }
unsigned sceDisplayGetVcount(void) { return retrace_count; }

void sceGuInit(void)
{
    Mtx44 projection;
    Mtx model;
    VIDEO_Init();
    VIDEO_SetPostRetraceCallback(on_retrace);
    video_mode = VIDEO_GetPreferredMode(NULL);
    VIDEO_Configure(video_mode);
    for (unsigned i = 0; i < XFB_COUNT; i++) {
        void *buffer = SYS_AllocateFramebuffer(video_mode);
        if (!buffer)
            abort();
        framebuffers[i] = MEM_K0_TO_K1(buffer);
    }
    VIDEO_SetNextFramebuffer(framebuffers[0]);
    VIDEO_SetBlack(true);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (video_mode->viTVMode & VI_NON_INTERLACE)
        VIDEO_WaitVSync();

    fifo = memalign(32, FIFO_SIZE);
    if (!fifo)
        abort();
    GX_Init(fifo, FIFO_SIZE);
    GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);
    GX_SetCopyClear((GXColor){0, 0, 0, 255}, 0xffffff);
    GX_SetDispCopySrc(0, 0, video_mode->fbWidth, video_mode->efbHeight);
    unsigned lines = GX_SetDispCopyYScale(GX_GetYScaleFactor(video_mode->efbHeight, video_mode->xfbHeight));
    GX_SetDispCopyDst(video_mode->fbWidth, lines);
    GX_SetCopyFilter(GX_FALSE, video_mode->sample_pattern, GX_TRUE, video_mode->vfilter);
    GX_SetFieldMode(video_mode->field_rendering, video_mode->viHeight == 2 * video_mode->xfbHeight);
    GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GX_SetColorUpdate(GX_TRUE);
    GX_SetCullMode(GX_CULL_NONE);
    GX_SetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);

    // Match the GameCube's 4:3 framebuffer with 4:3 logical coordinates.
    GX_SetViewport(0, 0, video_mode->fbWidth, video_mode->efbHeight, 0, 1);
    guOrtho(projection, 0, CUBE_DRAW_HEIGHT, 0, CUBE_DRAW_WIDTH, 0, 1);
    GX_LoadProjectionMtx(projection, GX_ORTHOGRAPHIC);
    guMtxIdentity(model);
    GX_LoadPosMtxImm(model, GX_PNMTX0);
    GX_SetCurrentMtx(GX_PNMTX0);

    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XY, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GX_SetNumChans(1);
    GX_SetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_VTX, 0, GX_DF_NONE, GX_AF_NONE);
    GX_SetNumTexGens(1);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
    GX_SetNumTevStages(1);

    GX_CopyDisp(framebuffers[0], GX_TRUE);
    GX_DrawDone();
}

void sceGuTerm(void)
{
    GX_DrawDone();
    VIDEO_SetBlack(true);
    VIDEO_Flush();
    free(fifo);
}

void sceGuStart(int mode, void *list)
{
    (void)mode;
    scratch = list;
    scratch_used = 0;
}

int sceGuCheckList(void) { return scratch_used; }
void *sceGuGetMemory(size_t size)
{
    void *p = scratch + scratch_used;
    scratch_used += (size + 15) & ~15;
    return p;
}

void sceGuFinish(void) { GX_Flush(); }
void sceGuSync(int mode, int what)
{
    (void)mode;
    (void)what;
    if (frame_copy_pending)
        GX_WaitDrawDone();
    else
        GX_DrawDone();
}
void sceGuDisplay(int enabled) { VIDEO_SetBlack(!enabled); VIDEO_Flush(); }

void cube_queue_frame_copy(void)
{
    // A late retrace can leave the previous XFB on screen and the next
    // one queued. Neither buffer is available for the GX copy.
    u32 irq = IRQ_Disable();
    void *displayed = VIDEO_GetCurrentFramebuffer();
    void *queued = VIDEO_GetNextFramebuffer();
    IRQ_Restore(irq);
    do {
        frame = (frame + 1) % XFB_COUNT;
    } while (framebuffers[frame] == displayed || framebuffers[frame] == queued);

    GX_CopyDisp(framebuffers[frame], GX_TRUE);
    GX_SetDrawDone();
    frame_copy_pending = true;
}

void sceGuSwapBuffers(void)
{
    GX_WaitDrawDone();
    frame_copy_pending = false;
    VIDEO_SetNextFramebuffer(framebuffers[frame]);
    VIDEO_Flush();
}

void sceGuEnable(int state) { if (state == GU_TEXTURE_2D) textured = true; }
void sceGuDisable(int state) { if (state == GU_TEXTURE_2D) textured = false; }

void sceGuScissor(int left, int top, int width, int height)
{
    unsigned x0 = left * video_mode->fbWidth / CUBE_DRAW_WIDTH;
    unsigned x1 = (left + width) * video_mode->fbWidth / CUBE_DRAW_WIDTH;
    unsigned y0 = top * video_mode->efbHeight / CUBE_DRAW_HEIGHT;
    unsigned y1 = (top + height) * video_mode->efbHeight / CUBE_DRAW_HEIGHT;
    GX_SetScissor(x0, y0, x1 - x0, y1 - y0);
}

static unsigned blend_factor(int factor, unsigned constant)
{
    switch (factor) {
    case GU_SRC_ALPHA: return GX_BL_SRCALPHA;
    case GU_ONE_MINUS_SRC_ALPHA: return GX_BL_INVSRCALPHA;
    case GU_DST_ALPHA: return GX_BL_DSTALPHA;
    case GU_ONE_MINUS_DST_ALPHA: return GX_BL_INVDSTALPHA;
    case GU_SRC_COLOR: return GX_BL_SRCCLR;
    case GU_DST_COLOR: return GX_BL_DSTCLR;
    case GU_ONE_MINUS_SRC_COLOR: return GX_BL_INVSRCCLR;
    case GU_ONE_MINUS_DST_COLOR: return GX_BL_INVDSTCLR;
    default: return constant ? GX_BL_ONE : GX_BL_ZERO;
    }
}

void sceGuBlendFunc(int op, int src, int dst, unsigned sf, unsigned df)
{
    GX_SetBlendMode(op == GU_REVERSE_SUBTRACT ? GX_BM_SUBTRACT : GX_BM_BLEND,
                    blend_factor(src, sf), blend_factor(dst, df), GX_LO_CLEAR);
}

void sceGuTexMode(int format, int mip, int a, int swizzled)
{
    (void)mip;
    (void)a;
    (void)swizzled;
    switch (format) {
    case GU_PSM_T8: tex_format = GX_TF_CI8; break;
    case GU_PSM_4444: tex_format = GX_TF_RGB5A3; break;
    default: tex_format = GX_TF_RGBA8; break;
    }
}

void cube_invalidate_textures(void) { texture_cache_dirty = true; }

static void refresh_texture_cache(void)
{
    if (texture_cache_dirty) {
        GX_InvalidateTexAll();
        for (unsigned i = 0; i < 16; i++)
            palettes[i] = NULL;
        next_palette_slot = 0;
        texture_cache_dirty = false;
    }
}

void sceGuClutLoad(int blocks, void *palette)
{
    GXTlutObj tlut;
    (void)blocks;
    refresh_texture_cache();
    for (unsigned i = 0; i < 16; i++) {
        if (palettes[i] == palette) {
            palette_slot = i;
            return;
        }
    }
    palette_slot = next_palette_slot;
    next_palette_slot = (next_palette_slot + 1) % 16;
    palettes[palette_slot] = palette;
    GX_InitTlutObj(&tlut, palette, GX_TL_RGB5A3, 256);
    GX_LoadTlut(&tlut, GX_TLUT0 + palette_slot);
}

void sceGuTexImage(int level, int width, int height, int stride, void *pixels)
{
    (void)level;
    (void)stride;
    refresh_texture_cache();
    tex_u_scale = 1.0f / width;
    tex_v_scale = 1.0f / height;
    if (tex_format == GX_TF_CI8) {
        GX_InitTexObjCI(&texture, pixels, width, height, tex_format,
                        GX_CLAMP, GX_CLAMP, GX_FALSE, GX_TLUT0 + palette_slot);
    } else {
        GX_InitTexObj(&texture, pixels, width, height, tex_format,
                      GX_CLAMP, GX_CLAMP, GX_FALSE);
    }
}

void sceGuTexFilter(int min, int mag)
{
    GX_InitTexObjLOD(&texture, min == GU_LINEAR ? GX_LINEAR : GX_NEAR,
                   mag == GU_LINEAR ? GX_LINEAR : GX_NEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
    GX_LoadTexObj(&texture, GX_TEXMAP0);
}

static void put_vertex(const Vertex *v)
{
    GX_Position2f32(v->x, v->y);
    GX_Color1u32(__builtin_bswap32(v->color));
    GX_TexCoord2f32(v->u * tex_u_scale, v->v * tex_v_scale);
}

void sceGuDrawArray(int primitive, int format, int count, const void *indices, const void *vertices)
{
    const Vertex *v = vertices;
    (void)format;
    (void)indices;
    if (tev_textured != textured) {
        GX_SetTevOrder(GX_TEVSTAGE0, textured ? GX_TEXCOORD0 : GX_TEXCOORDNULL,
                       textured ? GX_TEXMAP0 : GX_TEXMAP_NULL, GX_COLOR0A0);
        GX_SetTevOp(GX_TEVSTAGE0, textured ? GX_MODULATE : GX_PASSCLR);
        tev_textured = textured;
    }
    if (primitive == GU_SPRITES) {
        GX_Begin(GX_QUADS, GX_VTXFMT0, count * 2);
        for (int i = 0; i < count; i += 2) {
            Vertex tr = v[i], bl = v[i + 1];
            tr.x = v[i + 1].x;
            tr.u = v[i + 1].u;
            bl.x = v[i].x;
            bl.u = v[i].u;
            put_vertex(&v[i]);
            put_vertex(&tr);
            put_vertex(&v[i + 1]);
            put_vertex(&bl);
        }
    } else {
        GX_Begin(primitive == GU_QUADS ? GX_QUADS : GX_TRIANGLES, GX_VTXFMT0, count);
        for (int i = 0; i < count; i++)
            put_vertex(&v[i]);
    }
    GX_End();
}
