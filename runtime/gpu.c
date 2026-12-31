/* GfxEngine's Direct3D path on the card through SDL_GPU: RGBA8 textures that can be
 * render targets, draws collected per frame and replayed after one upload pass. */
#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>

#include "gpu_shaders.h"
#include "patchlist.h"
#include "rt.h"
#include "sharp.h"
#include "tl_fine_msl.h"

struct GpuTex {
    SDL_GPUTexture *tex;
    int w, h;
    uint64_t used_in;           /* the batch whose draws read or write it */
    uint64_t read_in;           /* the batch that reads only parts of it, and which: texels x0, y0, x1, y1 */
    int (*parts)[4];
    uint32_t nparts, cap_parts;
    bool cleared;               /* has content (else the first pass clears) */
    bool bare;                  /* cleared to nothing, alpha 0 */
    SharpSheet *sheet;
    bool keeps;                 /* the game's thread: it has a sheet, or will have */
    int late[4];                /* what its sheet has and the card has not: texels x0, y0, x1, y1 */
};

typedef struct {
    float x, y, z, rhw;
    uint32_t diffuse, specular; /* BGRA */
    float u, v;
} Vertex;

typedef enum { DRAW_TL, DRAW_SPRITE, DRAW_PASS, DRAW_MASK, DRAW_LIGHT, DRAW_SHADE } DrawHow;

typedef struct {
    GpuTex *target, *tex;
    GpuState st;
    uint32_t first, count;      /* DRAW_MASK: count of net, from the corner first */
    DrawHow how;
    GpuTex *glow;               /* DRAW_SPRITE: the second target */
    GpuTex *more[5];
    int pass;                   /* which pass, or of DRAW_SPRITE: coarse, sharp, a house of tiles */
    uint32_t extra;             /* first of its values in extras */
    uint32_t tiles;             /* the same of a house's tiles, from 1, or 0 */
} Draw;

typedef struct {
    GpuTex *tex;
    void *pixels;               /* RGBA8, w * h */
    int x, y, w, h;
} Upload;

static SDL_GPUDevice *device;
static SDL_GPUGraphicsPipeline *pipe_blend, *pipe_opaque;
static SDL_GPUSampler *samplers[2][2];      /* [linear][wrap] */
static SDL_GPUGraphicsPipeline *sprite_pipe[3][2], *pass_pipe[WORLD_PASSES], *mask_pipe, *light_pipe, *shade_pipe;
static GpuTex *white;
static GpuTex *world_target, *world_glow;
static GpuWorld world_now;
static GpuSprite sprite_now;
static const SharpPic *last_pic;
static float last_rect[4];

static Vertex *verts;
static uint32_t nverts, cap_verts;
static Draw *draws;
static uint32_t ndraws, cap_draws;
static Upload *uploads;
static uint32_t nuploads, cap_uploads;
static float (*extras)[4];
static uint32_t nextras, cap_extras;
static uint64_t batch = 1;
static void record(void);
static GpuTex *tex_new(int w, int h, SDL_GPUTextureFormat format);
static SDL_GPUBuffer *vbuf, *net;
static int net_cols, net_rows;
static uint32_t vbuf_bytes;

static void *grow(void *p, uint32_t *cap, uint32_t need, size_t size)
{
    if (need <= *cap)
        return p;
    uint32_t n = *cap ? *cap : 256;
    while (n < need)
        n *= 2;
    p = realloc(p, n * size);
    if (!p)
        fatal("out of memory for the GPU batch");
    *cap = n;
    return p;
}

static SDL_GPUShader *shader(const unsigned char *spirv, size_t nspirv, const unsigned char *msl, size_t nmsl,
                             const unsigned char *dxbc, size_t ndxbc, SDL_GPUShaderStage stage, int samplers_n)
{
    SDL_GPUShaderFormat have = SDL_GetGPUShaderFormats(device);
    SDL_GPUShaderCreateInfo ci = {.stage = stage, .num_samplers = (Uint32)samplers_n, .num_uniform_buffers = 1};
    if (have & SDL_GPU_SHADERFORMAT_SPIRV) {
        ci.code = spirv, ci.code_size = nspirv, ci.format = SDL_GPU_SHADERFORMAT_SPIRV, ci.entrypoint = "main";
    } else if (have & SDL_GPU_SHADERFORMAT_DXBC) {
        ci.code = dxbc, ci.code_size = ndxbc, ci.format = SDL_GPU_SHADERFORMAT_DXBC, ci.entrypoint = "main";
    } else if (have & SDL_GPU_SHADERFORMAT_MSL) {
        /* spirv-cross names the MSL entry point main0 */
        ci.code = msl, ci.code_size = nmsl - 1, ci.format = SDL_GPU_SHADERFORMAT_MSL, ci.entrypoint = "main0";
    } else {
        fatal("the GPU takes none of the shader formats built in");
    }
    SDL_GPUShader *s = SDL_CreateGPUShader(device, &ci);
    if (!s)
        fatal("GPU shader: %s", SDL_GetError());
    return s;
}

/* how colours meet: written, blended, added, or a sprite's (the map and what glows on it) */
typedef enum { MIX_NONE, MIX_BLEND, MIX_ADD, MIX_MASK, MIX_SPRITE, MIX_SPRITE_OPAQUE } Mix;

static SDL_GPUGraphicsPipeline *pipeline(SDL_GPUShader *vs, SDL_GPUShader *fs, Mix mix)
{
    bool blend = mix == MIX_BLEND || mix == MIX_SPRITE;
    SDL_GPUVertexBufferDescription vb = {.slot = 0, .pitch = sizeof(Vertex),
                                         .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX};
    static const SDL_GPUVertexAttribute corner[4] = {
        {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(GpuCorner, x)},
        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(GpuCorner, color[0])},
        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(GpuCorner, color[1])},
        {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(GpuCorner, color[2])},
    };
    static const SDL_GPUVertexAttribute attrs[4] = {
        {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(Vertex, x)},
        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(Vertex, diffuse)},
        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, offsetof(Vertex, specular)},
        {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, u)},
    };
    SDL_GPUColorTargetDescription cts[2] = {{.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM},
                                            {.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM}};
#define ct cts[0]
    if (mix == MIX_MASK)
        ct.format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    if (mix == MIX_ADD)
        ct.blend_state = (SDL_GPUColorTargetBlendState){
            .src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
            .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
            .color_blend_op = SDL_GPU_BLENDOP_ADD,
            .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
            .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
            .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
            .enable_blend = true,
        };
    /* what stands in front covers what glows behind it; premultiplied */
    cts[1].blend_state = (SDL_GPUColorTargetBlendState){
        .src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
        .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        .color_blend_op = SDL_GPU_BLENDOP_ADD,
        .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
        .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
        .enable_blend = true,
    };
    if (blend)
        /* SRCALPHA / INVSRCALPHA, the one blend GfxEngine sets; the target
         * keeps alpha 1 like a 16-bit back buffer without alpha */
        ct.blend_state = (SDL_GPUColorTargetBlendState){
            .src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA,
            .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .color_blend_op = SDL_GPU_BLENDOP_ADD,
            .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO,
            .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
            .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
            .enable_blend = true,
        };
    SDL_GPUGraphicsPipelineCreateInfo ci = {
        .vertex_shader = vs,
        .fragment_shader = fs,
        .vertex_input_state = {.vertex_buffer_descriptions = &vb, .num_vertex_buffers = 1,
                               .vertex_attributes = mix == MIX_MASK ? corner : attrs, .num_vertex_attributes = 4},
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .rasterizer_state = {.fill_mode = SDL_GPU_FILLMODE_FILL, .cull_mode = SDL_GPU_CULLMODE_NONE},
        .target_info = {.color_target_descriptions = cts, .num_color_targets = mix >= MIX_SPRITE ? 2 : 1},
    };
#undef ct
    return SDL_CreateGPUGraphicsPipeline(device, &ci);
}

#ifdef WORLD_FX
extern const unsigned char world_metal[];
extern const unsigned long world_metal_size;
#else
static const unsigned char world_metal[1];
static const unsigned long world_metal_size;
#endif

/* the shaders of the living map, Metal only: they go on where tl_fine_msl ends */
static void world_pipelines(SDL_GPUShader *vs)
{
    if (!world_metal_size || !(SDL_GetGPUShaderFormats(device) & SDL_GPU_SHADERFORMAT_MSL))
        return;
    size_t n = sizeof tl_fine_msl - 1 + world_metal_size;
    char *src = malloc(n + 1);
    if (!src)
        fatal("out of memory for a shader");
    memcpy(src, tl_fine_msl, sizeof tl_fine_msl - 1);
    memcpy(src + sizeof tl_fine_msl - 1, world_metal, world_metal_size);
    src[n] = 0;
    static const struct {
        const char *name;
        SDL_GPUGraphicsPipeline **pipe;
        Mix mix;
        Uint32 samplers;
    } all[] = {
        {"world_sprite", &sprite_pipe[0][1], MIX_SPRITE, 6},
        {"world_sprite", &sprite_pipe[0][0], MIX_SPRITE_OPAQUE, 6},
        {"world_sharp", &sprite_pipe[1][1], MIX_SPRITE, 6},
        {"world_sharp", &sprite_pipe[1][0], MIX_SPRITE_OPAQUE, 6},
        {"world_house", &sprite_pipe[2][1], MIX_SPRITE, 6},
        {"world_house", &sprite_pipe[2][0], MIX_SPRITE_OPAQUE, 6},
        {"world_ground", &pass_pipe[WORLD_GROUND], MIX_NONE, 5},
        {"world_light", &pass_pipe[WORLD_LIGHT], MIX_NONE, 5},
        {"world_copy", &pass_pipe[WORLD_COPY], MIX_NONE, 5},
        {"world_snowed", &pass_pipe[WORLD_SNOWED], MIX_NONE, 5},
        {"world_small", &pass_pipe[WORLD_SMALL], MIX_NONE, 5},
        {"world_mask", &mask_pipe, MIX_MASK, 0},
        {"world_spot", &light_pipe, MIX_ADD, 0},
        {"world_shade", &shade_pipe, MIX_NONE, 1},
    };
    SDL_GPUShaderCreateInfo ground = {.code = (const Uint8 *)src, .code_size = n, .entrypoint = "world_corner",
                                      .format = SDL_GPU_SHADERFORMAT_MSL, .stage = SDL_GPU_SHADERSTAGE_VERTEX,
                                      .num_uniform_buffers = 1};
    SDL_GPUShader *corners = SDL_CreateGPUShader(device, &ground);
    for (size_t i = 0; i < SDL_arraysize(all); i++) {
        SDL_GPUShaderCreateInfo ci = {.code = (const Uint8 *)src, .code_size = n, .entrypoint = all[i].name,
                                      .format = SDL_GPU_SHADERFORMAT_MSL, .stage = SDL_GPU_SHADERSTAGE_FRAGMENT,
                                      .num_samplers = all[i].samplers, .num_uniform_buffers = 1};
        SDL_GPUShader *fs = SDL_CreateGPUShader(device, &ci);
        *all[i].pipe = fs && corners ? pipeline(all[i].mix == MIX_MASK ? corners : vs, fs, all[i].mix) : NULL;
        if (!*all[i].pipe) {
            /* the game itself does without them */
            rt_log("GPU shader %s: %s, the map stays as the game draws it", all[i].name, SDL_GetError());
            for (size_t j = 0; j < i; j++) {
                SDL_ReleaseGPUGraphicsPipeline(device, *all[j].pipe);
                *all[j].pipe = NULL;
            }
            SDL_ReleaseGPUShader(device, fs);
            break;
        }
        SDL_ReleaseGPUShader(device, fs);
    }
    SDL_ReleaseGPUShader(device, corners);
    free(src);
}

bool gpu_world(void) { return render_on_gpu() && sprite_pipe[0][1]; }

/* The card draws the Direct3D path unless software_render is on or SDL_GPU finds no
 * card (old or virtual machines); then GfxEngine renders in software. Decided once. */
bool render_on_gpu(void)
{
    static int on = -1;
    if (on < 0) {
        on = !patch_on(P_SOFTWARE_RENDER) && gpu_device();
        if (!on && !patch_on(P_SOFTWARE_RENDER))
            rt_log("no graphics card SDL_GPU can use: the game draws in software");
    }
    return on;
}

SDL_GPUDevice *gpu_device(void)
{
    static bool tried;
    if (device || tried)
        return device;
    tried = true;
    if (!SDL_WasInit(SDL_INIT_VIDEO)) {
        /* headless: SDL_GPU still wants the video subsystem, though no
         * window will ever open */
        if (opt.headless)
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            rt_log("no GPU device: %s", SDL_GetError());
            return NULL;
        }
    }
    device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_DXBC | SDL_GPU_SHADERFORMAT_MSL,
                                 false, NULL);
    if (!device) {
        rt_log("no GPU device: %s", SDL_GetError());
        return NULL;
    }
    SDL_GPUShader *vs = shader(tl_vert_spirv, sizeof tl_vert_spirv, tl_vert_msl, sizeof tl_vert_msl, tl_vert_dxbc,
                               sizeof tl_vert_dxbc, SDL_GPU_SHADERSTAGE_VERTEX, 0);
    SDL_GPUShader *fs = shader(tl_frag_spirv, sizeof tl_frag_spirv, (const unsigned char *)tl_fine_msl, sizeof tl_fine_msl, tl_frag_dxbc,
                               sizeof tl_frag_dxbc, SDL_GPU_SHADERSTAGE_FRAGMENT, 1);
    pipe_blend = pipeline(vs, fs, MIX_BLEND);
    pipe_opaque = pipeline(vs, fs, MIX_NONE);
    if (!pipe_blend || !pipe_opaque)
        fatal("GPU pipeline: %s", SDL_GetError());
    world_pipelines(vs);
    SDL_ReleaseGPUShader(device, vs);
    SDL_ReleaseGPUShader(device, fs);
    for (int lin = 0; lin < 2; lin++)
        for (int wrap = 0; wrap < 2; wrap++) {
            SDL_GPUSamplerAddressMode a = wrap ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT
                                               : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            SDL_GPUFilter f = lin ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
            SDL_GPUSamplerCreateInfo ci = {.min_filter = f, .mag_filter = f,
                                           .mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
                                           .address_mode_u = a, .address_mode_v = a, .address_mode_w = a};
            if (!(samplers[lin][wrap] = SDL_CreateGPUSampler(device, &ci)))
                fatal("GPU sampler: %s", SDL_GetError());
        }
    white = gpu_tex_new(1, 1);
    uint32_t px = 0xffffffffu;
    gpu_tex_upload(white, &px, 0, 0, 1, 1);
    SDL_PropertiesID props = SDL_GetGPUDeviceProperties(device);
    rt_log("GPU: %s, %s, driver %s", SDL_GetGPUDeviceDriver(device),
           SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_NAME_STRING, "unnamed"),
           SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING, "of unknown version"));
    sharp_ready();              /* its threads and locks, before two threads ask for them */
    draw_start();
    return device;
}

GpuTex *gpu_tex_new(int w, int h) { return tex_new(w, h, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM); }
GpuTex *gpu_tex_new_mask(int w, int h) { return tex_new(w, h, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT); }

typedef struct { GpuTex *t; SDL_GPUTextureFormat format; } Make;

static void make_job(void *args)
{
    const Make *m = args;
    GpuTex *t = m->t;
    SDL_GPUTextureCreateInfo ci = {.type = SDL_GPU_TEXTURETYPE_2D, .format = m->format,
                                   .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
                                   .width = (Uint32)t->w, .height = (Uint32)t->h, .layer_count_or_depth = 1,
                                   .num_levels = 1};
    if (!(t->tex = SDL_CreateGPUTexture(device, &ci)))
        fatal("GPU texture %dx%d: %s", t->w, t->h, SDL_GetError());
}

static GpuTex *tex_new(int w, int h, SDL_GPUTextureFormat format)
{
    GpuTex *t = calloc(1, sizeof *t);
    if (!t)
        fatal("out of memory for a texture");
    t->w = w;
    t->h = h;
    draw_later(make_job, &(Make){t, format}, sizeof(Make));
    return t;
}

static void free_job(void *args)
{
    GpuTex *t = *(GpuTex **)args;
    bool waits = t->used_in == batch || t->read_in == batch;
    /* also what has been sent to but not drawn yet, and what a sharp figure only names: a game that is left
     * lets go of all its pages in the midst of a batch */
    for (uint32_t i = 0; i < nuploads && !waits; i++)
        waits = uploads[i].tex == t;
    for (uint32_t i = 0; i < ndraws && !waits; i++)
        waits = draws[i].tex == t;
    if (waits)
        record();
    sharp_free(t->sheet);
    SDL_ReleaseGPUTexture(device, t->tex);
    free(t->parts);
    free(t);
}

void gpu_tex_free(GpuTex *t)
{
    if (!t)
        return;
    video_gpu_freed(t);         /* the drawer's own go through free_job at once: video.c knows none of them */
    draw_later(free_job, &t, sizeof t);
}

SDL_GPUTexture *gpu_tex_handle(GpuTex *t)
{
    draw_wait(draw_mark());
    return t->tex;
}

static void clear_job(void *args) { gpu_tex_clear(*(GpuTex **)args); }

void gpu_tex_clear(GpuTex *t)
{
    if (!draw_here()) {
        draw_later(clear_job, &t, sizeof t);
        return;
    }
    if (t->used_in == batch || t->read_in == batch)
        record();
    t->cleared = false;
    t->bare = true;
}

/* An upload goes to the card before everything drawn in its batch, so it needs a new one only where a draw has
 * read what it changes. The game loads figures into its cache pages all through a frame, and every new batch
 * makes the card load and store the whole picture again: that was more than half of its work. */
static bool read_before(const GpuTex *t, int x, int y, int w, int h)
{
    if (t->used_in == batch)
        return true;
    for (uint32_t i = 0; t->read_in == batch && i < t->nparts; i++)
        if (t->parts[i][0] < x + w && t->parts[i][2] > x && t->parts[i][1] < y + h && t->parts[i][3] > y)
            return true;
    return false;
}

static void read_part(GpuTex *t, const Vertex *v, uint32_t n)
{
    float u0 = v[0].u, u1 = u0, v0 = v[0].v, v1 = v0;
    for (uint32_t i = 1; i < n; i++)
        u0 = SDL_min(u0, v[i].u), u1 = SDL_max(u1, v[i].u), v0 = SDL_min(v0, v[i].v), v1 = SDL_max(v1, v[i].v);
    if (u0 < 0 || v0 < 0 || u1 > 1 || v1 > 1) {
        t->used_in = batch;     /* it repeats */
        return;
    }
    if (t->read_in != batch)
        t->read_in = batch, t->nparts = 0;
    t->parts = grow(t->parts, &t->cap_parts, t->nparts + 1, sizeof *t->parts);
    int *p = t->parts[t->nparts++];
    p[0] = (int)(u0 * (float)t->w), p[1] = (int)(v0 * (float)t->h);
    p[2] = (int)SDL_ceilf(u1 * (float)t->w), p[3] = (int)SDL_ceilf(v1 * (float)t->h);
}

static void upload_job(void *args)
{
    const Upload *u = args;
    gpu_tex_upload_own(u->tex, u->pixels, u->x, u->y, u->w, u->h);
}

void gpu_tex_upload_own(GpuTex *t, uint32_t *rgba, int x, int y, int w, int h)
{
    if (!draw_here()) {
        draw_later(upload_job, &(Upload){t, rgba, x, y, w, h}, sizeof(Upload));
        return;
    }
    if (read_before(t, x, y, w, h))
        record();
    uploads = grow(uploads, &cap_uploads, nuploads + 1, sizeof *uploads);
    Upload *u = &uploads[nuploads++];
    *u = (Upload){t, rgba, x, y, w, h};
    if (x == 0 && y == 0 && w == t->w && h == t->h)
        t->cleared = true;
}

void gpu_tex_upload(GpuTex *t, const uint32_t *rgba, int x, int y, int w, int h)
{
    uint32_t *own = malloc((size_t)w * h * 4);
    if (!own)
        fatal("out of memory for a texture upload");
    memcpy(own, rgba, (size_t)w * h * 4);
    gpu_tex_upload_own(t, own, x, y, w, h);
}

/* A sheet has the pixels, and nearly every figure is drawn from its sharp picture or from own_pages: far out over an
 * army that saves sending 25 MB in each frame. Whoever does draw from the page brings them first. */
static void bring(GpuTex *t)
{
    int x = t->late[0], y = t->late[1], w = t->late[2] - x, h = t->late[3] - y;
    if (w <= 0 || !t->sheet)
        return;
    uint32_t *own = malloc((size_t)w * h * 4);
    if (!own)
        fatal("out of memory for a texture upload");
    for (int i = 0; i < h; i++)
        memcpy(own + (size_t)i * w, t->sheet->px + (size_t)(y + i) * t->w + x, (size_t)w * 4);
    memset(t->late, 0, sizeof t->late);
    gpu_tex_upload_own(t, own, x, y, w, h);
}

typedef struct { GpuTex *t; const uint32_t *table; int x, y, w, h; bool sheet, on; _Alignas(16) uint8_t px[]; } Fill;

static void fill_job(void *args)
{
    const Fill *f = args;
    GpuTex *t = f->t;
    const int w = f->w, h = f->h;
    uint32_t *to = NULL, wide = (uint32_t)w;
    if (!f->on)
        bring(t);               /* what waits is older than this, and the sheet may go */
    if (f->sheet) {
        if ((to = sharp_sheet(&t->sheet, f->on, t->w, t->h)))
            to += (size_t)f->y * t->w + f->x, wide = (uint32_t)t->w;
    }
    uint32_t *own = to ? NULL : malloc((size_t)w * h * 4);
    if (!to && !(to = own))
        fatal("out of memory for a texture upload");
    for (int y = 0; y < h; y++) {
        uint32_t *out = to + (size_t)y * wide;
        const uint16_t *in = (const uint16_t *)f->px + (size_t)y * w;
        if (!f->table)
            memcpy(out, f->px + (size_t)y * w * 4, (size_t)w * 4);
        for (int x = 0; f->table && x < w; x++)
            out[x] = f->table[in[x]];
    }
    if (own) {
        gpu_tex_upload_own(t, own, f->x, f->y, w, h);
        return;
    }
    int *r = t->late;
    bool none = r[0] >= r[2];
    r[0] = none ? f->x : SDL_min(r[0], f->x), r[1] = none ? f->y : SDL_min(r[1], f->y);
    r[2] = none ? f->x + w : SDL_max(r[2], f->x + w), r[3] = none ? f->y + h : SDL_max(r[3], f->y + h);
}

void gpu_tex_fill(GpuTex *t, const void *px, uint32_t pitch, const uint32_t *table, int x, int y, int w, int h, bool sheet)
{
    const size_t row = (size_t)w * (table ? 2 : 4), n = sizeof(Fill) + row * (size_t)h;
    const bool now = draw_here();
    Fill *f = now ? malloc(n) : draw_room(fill_job, n);
    if (!f)
        fatal("out of memory for a texture upload");
    *f = (Fill){t, table, x, y, w, h, sheet, sheet && sharp_ready()};
    t->keeps = f->on;
    for (int i = 0; i < h; i++)
        memcpy(f->px + (size_t)i * row, (const uint8_t *)px + (size_t)i * pitch, row);
    if (!now) {
        draw_post();
        return;
    }
    fill_job(f);
    free(f);
}

bool gpu_tex_keeps(const GpuTex *t) { return t->keeps; }

/* whoever calls it says what is read of tex */
static Draw *put_draw(GpuTex *target, GpuTex *tex, const GpuState *st, const Vertex *v, uint32_t n)
{
    verts = grow(verts, &cap_verts, nverts + n, sizeof *verts);
    if (n)
        memcpy(verts + nverts, v, n * sizeof *v);
    draws = grow(draws, &cap_draws, ndraws + 1, sizeof *draws);
    Draw *d = &draws[ndraws++];
    *d = (Draw){.target = target, .tex = tex, .st = *st, .first = nverts, .count = n};
    nverts += n;
    target->used_in = batch;
    return d;
}

static Draw *add_draw(GpuTex *target, GpuTex *tex, const GpuState *st, const Vertex *v, uint32_t n)
{
    bring(tex);
    read_part(tex, v, n);
    return put_draw(target, tex, st, v, n);
}

static uint32_t add_extra(const void *values, uint32_t n)
{
    extras = grow(extras, &cap_extras, nextras + n, sizeof *extras);
    memcpy(extras + nextras, values, n * sizeof *extras);
    return (nextras += n) - n;
}

/* a picture of the map: its sharp one if it is there, and what world.metal wants to know of it */
#define KEPT 256
static struct {
    GpuTex *target, *tex;
    GpuState st;
    GpuSprite sprite;
    Vertex v[6];
} kept[KEPT], last_drawn;
static int nkept;

#define STILLS 4096
/* The last finished picture of each building and tree, where it stands on the map. It stays for the moment the
 * sharp one of its next step takes, instead of a flash of the coarse one. */
static struct {
    const SharpPic *pic;
    uint64_t key, written;
    uint32_t id, species;
    float x, y, w, h;
    uint64_t drawn;                 /* the frame that drew it last, and how large it was there */
    int sw, sh;
    bool tiled;
    uint32_t tiles[SHARP_TILES];
} stills[STILLS];
static uint64_t world_frame;

/* The place in stills, or -1 for what comes after it under the same number: smoke, or the walls that rise in
 * a scaffold. That has a place of its own. */
static int still_of(uint32_t id, int sw, int sh)
{
    int k = 0;
    uint64_t oldest = UINT64_MAX;
    for (uint32_t i = 0; i < 8; i++) {
        int at = (int)((id + i * 61) % STILLS);
        if (stills[at].drawn && stills[at].id == id) {
            k = at;
            break;
        }
        if (stills[at].drawn < oldest)
            oldest = stills[at].drawn, k = at;
    }
    if (stills[k].id != id || stills[k].species != (uint32_t)sprite_now.species)
        stills[k].pic = NULL, stills[k].drawn = 0;
    if (stills[k].drawn == world_frame && (stills[k].sw != sw || stills[k].sh != sh))
        return -1;
    stills[k].id = id, stills[k].species = (uint32_t)sprite_now.species;
    stills[k].drawn = world_frame, stills[k].sw = sw, stills[k].sh = sh;
    return k;
}

/* A finished picture of the same tree, bush or stone in another step of its swaying, for as long as the
 * right one is not there: the game's own beside it would flash, leaves on a bare tree. */
static const SharpPic *like_it(const SharpPic *pic, int sw, int sh)
{
    static struct { const SharpPic *pic; uint64_t key; int kind, species, w, h; } like[256][16];
    static uint8_t next[256];
    int kind = (int)sprite_now.kind, species = (int)sprite_now.species, off = kind == SPRITE_TREE ? 4 : 0, near_by = 99, best = -1;
    uint32_t set = ((uint32_t)kind * 97 + (uint32_t)species) % 256;
    for (int i = 0; i < 16; i++) {
        int far = abs(like[set][i].w - sw) + abs(like[set][i].h - sh);
        if (!like[set][i].pic || like[set][i].kind != kind || like[set][i].species != species || far > off * 2 || far >= near_by)
            continue;
        if (pic ? far == 0 : sharp_still(like[set][i].pic, like[set][i].key, NULL, 0))
            near_by = far, best = i;
    }
    if (!pic)
        return best < 0 ? NULL : like[set][best].pic;
    if (best < 0)
        best = next[set]++ % 16;
    like[set][best].pic = pic, like[set][best].key = pic->key, like[set][best].kind = kind, like[set][best].species = species;
    like[set][best].w = sw, like[set][best].h = sh;
    return pic;
}

/* The game writes its cache page anew about ten times a frame. What is drawn from it with the game's own pixels
 * gets a place on a page of our own that nothing else is written to in the same frame, else every time would
 * need a new batch (gpu_tex_upload). A wood seen from far fills more than one page. */
#define OWN_PAGE 2048
#define OWN_PAGES 6
static GpuTex *own_pages[OWN_PAGES];
static int own_page, own_x, own_y, own_row;
static uint64_t own_round;      /* a new one with each frame and each time the last page is full */

/* The shadows of a frame, by the page their pictures are on: one draw for each page. */
static struct { GpuTex *tex; Vertex *v; uint32_t n, cap; } shades[32];
static int nshades;

/* the page it is on now, NULL for none */
static GpuTex *own_place(const SharpSheet *s, int sx, int sy, int sw, int sh, int at[2])
{
    int w = sw + 2, h = sh + 2;         /* and what lies around it, which filters read */
    if (!s || sw < 1 || sh < 1 || w > OWN_PAGE / 2 || h > OWN_PAGE / 2)
        return NULL;
    /* the same tuft of grass again and again: once is enough */
    static struct { uint64_t round, written, where; GpuTex *page; int x, y; } known[1024];
    uint64_t where = (uint64_t)sx << 48 | (uint64_t)sy << 32 | (uint64_t)sw << 16 | (uint64_t)sh;
    uint64_t i = (where ^ s->written) * 0x9e3779b97f4a7c15u >> 54;
    if (known[i].round == own_round && known[i].written == s->written && known[i].where == where) {
        at[0] = known[i].x, at[1] = known[i].y;
        return known[i].page;
    }
    if (own_x + w > OWN_PAGE)
        own_x = 0, own_y += own_row, own_row = 0;
    if (own_y + h > OWN_PAGE) {
        own_x = own_y = own_row = 0;
        if (own_page < OWN_PAGES - 1) {
            own_page++;
        } else {
            /* over the first ones: gpu_tex_upload sees to that, but shadows are drawn at the end */
            own_round++;
            for (int k = 0; k < nshades; k++)
                if (shades[k].tex == own_pages[own_page])
                    shades[k].n = 0;
        }
    }
    static uint32_t px[OWN_PAGE / 2 * OWN_PAGE / 2];
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int fx = sx + x - 1, fy = sy + y - 1;
            px[y * w + x] = fx < 0 || fy < 0 || fx >= s->w || fy >= s->h ? 0 : s->px[fy * s->w + fx];
        }
    GpuTex *page = own_pages[own_page];
    if (!page)
        page = own_pages[own_page] = gpu_tex_new(OWN_PAGE, OWN_PAGE);
    gpu_tex_upload(page, px, own_x, own_y, w, h);
    at[0] = own_x + 1, at[1] = own_y + 1;
    known[i].round = own_round, known[i].written = s->written, known[i].where = where, known[i].page = page, known[i].x = at[0], known[i].y = at[1];
    own_x += w, own_row = SDL_max(own_row, h);
    return page;
}


/* The picture laid down on the ground: each row as far along the sun's way as it is high above the foot. A house
 * stands on a line that rises to both sides, so it goes in strips, each with its own foot. */
static void cast_shadow(const SharpPic *p, float x0, float y0, float x1, float y1, float tall)
{
    float along = world_now.v[8][0], away = world_now.v[8][1], zx = (x1 - x0) / (float)p->w, zy = (y1 - y0) / (float)p->h;
    GpuTex *tex = world_now.v[2][2] > 0.5f && p->snow ? p->snow : p->hd;
    float fine = p->key ? 1 : 2, tw = (float)tex->w * fine, th = (float)tex->h * fine;    /* the game's own pixels, which have no key, are half as fine */
    int k = 0, foot = 0;
    while (k < nshades && shades[k].tex != tex)
        k++;
    if (k == (int)SDL_arraysize(shades))
        return;
    if (k == nshades)
        shades[nshades++].tex = tex, shades[k].n = 0;
    for (int c = 0; c < p->w; c++)
        foot = SDL_max(foot, p->bottom[c]);
    bool wide = p->kind == SPRITE_BUILDING || p->kind == SPRITE_STONE;
    int strips = wide ? SDL_clamp(p->w / 12, 1, 24) : 1;
    float from = 0, from_foot = 0;
    for (int i = 0; i <= strips; i++) {
        float col = (float)(p->w * i) / (float)strips, at = (float)foot;
        if (wide) {
            /* the lowest of the wall near by: gaps under a roof do not count */
            int low = -1;
            for (int c = SDL_max(0, (int)col - 9); c < SDL_min(p->w, (int)col + 9); c++)
                low = SDL_max(low, p->bottom[c]);
            at = (float)low;
        }
        if (i && at >= 0 && from_foot >= 0) {
            shades[k].v = grow(shades[k].v, &shades[k].cap, shades[k].n + 6, sizeof(Vertex));
            Vertex q[4];
            for (int j = 0; j < 4; j++) {
                float c = j & 1 ? col : from, f = j & 1 ? at : from_foot, high = j & 2 ? SDL_min(f, tall) : 0;
                q[j] = (Vertex){x0 + c * zx + high * zy * along - 0.5f, y0 + (f + 1) * zy - high * zy * away - 0.5f, 0, 1, 0xffffffffu, 0,
                                ((float)p->x + c * 2) / tw, ((float)p->y + (f - high) * 2 + 1) / th};
            }
            const Vertex six[6] = {q[0], q[1], q[2], q[1], q[3], q[2]};
            memcpy(shades[k].v + shades[k].n, six, sizeof six);
            shades[k].n += 6;
        }
        from = col, from_foot = at;
    }
}

/* The game's own picture as cast_shadow wants it, while the sharp one is not there yet: else the shadow painted in it
 * shows for that moment, on the other side. NULL for what throws none. From a place of our own: the shadows are
 * drawn at the end, and by then the game has written over its sheet. */
static const SharpPic *plain_pic(GpuTex *tex, int x, int y, int w, int h, int kind)
{
    static SharpPic p;
    static int16_t bottom[1024];
    int at[2];
    if (!CASTS(kind) || w > (int)SDL_arraysize(bottom) || x < 0 || y < 0 || x + w > tex->w || y + h > tex->h || !throws_shadow(kind, w, h))
        return NULL;
    GpuTex *page = own_place(tex->sheet, x, y, w, h, at);
    if (!page)
        return NULL;
    for (int c = 0; c < w; c++) {
        bottom[c] = -1;
        for (int r = h - 1; r >= 0 && bottom[c] < 0; r--)
            if (tex->sheet->px[(y + r) * tex->w + x + c] >> 24 > 250)
                bottom[c] = (int16_t)r;
    }
    p = (SharpPic){.hd = page, .x = at[0] * 2, .y = at[1] * 2, .w = w, .h = h, .kind = kind, .bottom = bottom};
    return &p;
}

typedef struct { GpuTex *target; float scale; } Shades;
static void shades_job(void *args) { gpu_world_shades(((Shades *)args)->target, ((Shades *)args)->scale); }

void gpu_world_shades(GpuTex *target, float scale)
{
    if (!draw_here()) {
        draw_later(shades_job, &(Shades){target, scale}, sizeof(Shades));
        return;
    }
    GpuState st = {.scissor = {0, 0, target->w, target->h}};
    for (int i = 0; i < nshades; i++) {
        for (uint32_t k = 0; k < shades[i].n; k++)
            shades[i].v[k].x /= scale, shades[i].v[k].y /= scale;
        if (shades[i].n)
            add_draw(target, shades[i].tex, &st, shades[i].v, shades[i].n)->how = DRAW_SHADE;
    }
    nshades = 0;
}

/* Building sites. The game draws two pictures, the frame and then the finished house over it, each cut off at the
 * height it has reached. Both come whole here, cut into their stones, beams and tiles, which world.metal sets one
 * after the other (built). */
#define SITES 128
#include "scaffold.h"
#define ROPE_PIECE 240
#include "housework.h"

/* behind: the foundation and the scaffold at the back, before the house is drawn; wood: the scaffold in front */
static struct { uint32_t id; uint64_t frame, seen; float passed, done[2], near_end, reach, walls, laid, high; bool whole, framed; const Plan *plan; Side front, rear; GpuTex *wood, *behind; uint32_t key, behind_key; const uint32_t *px; int page, w, h; float x0, y0; GpuTex *frame_tex; uint32_t frame_key; bool hoist; float hoist_x, hoist_y, ground; } sites[SITES];

/* Which piece of the picture each pixel belongs to: its number in the order of work, low and high byte. */
#define PIECE_KINDS 48
typedef struct { uint64_t hash, seen; GpuTex *tex; int w, h, n; const Plan *plan; float turn[HOUSE_ITEMS]; } Pieces;

static const Pieces *pieces_of(const uint32_t *px, int page, int w, int h, const Plan *plan, bool frame)
{
    static Pieces kept[PIECE_KINDS];
    uint64_t v = 1469598103934665603ull ^ (uint64_t)(w * 4096 + h + (plan ? 1 << 30 : 0) + (frame ? 1 << 29 : 0));
    int old = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            v = (v ^ px[y * page + x]) * 1099511628211ull;
    for (int i = 0; i < PIECE_KINDS; i++) {
        if (kept[i].tex && kept[i].hash == v) {
            kept[i].seen = world_frame;
            return &kept[i];
        }
        if (kept[i].seen < kept[old].seen)
            old = i;
    }
    Pieces *p = &kept[old];
    uint32_t *out = malloc((size_t)w * (size_t)h * 4);
    if (!out)
        fatal("out of memory for a building site");
    if (p->tex)
        free_job(&p->tex);
    *p = (Pieces){v, world_frame, gpu_tex_new(w, h), w, h, .plan = plan};
    p->n = cut_pieces(px, page, w, h, plan, frame, out, p->turn);
    gpu_tex_upload(p->tex, out, 0, 0, w, h);
    free(out);
    return p;
}

/* Pieces set so far, the last one still on its way: a third of a second each, faster when the game is far ahead.
 * It never stops halfway, or a stone would hang in the air while the builders wait for goods. */
static float grows(int i, int part, float to, const Pieces *p)
{
    float *is = &sites[i].done[part], passed = sites[i].passed, whole = floorf(to * (float)p->n + 0.01f), last = 0;
    /* nor does it stop within the roof's timber: a beam would hang without its posts */
    for (int k = 0; k < HOUSE_ITEMS; k++)
        last = SDL_max(last, p->turn[k]);
    if (whole > p->turn[0] && whole <= last)
        whole = p->turn[0];
    if (*is > whole || *is < 0 || passed > 2)
        *is = whole;
    else
        *is = SDL_min(whole, *is + passed * SDL_max(3.0f, (whole - *is) * 0.8f));
    return *is;
}

static void site_clear(int i)
{
    GpuTex **all[] = {&sites[i].wood, &sites[i].behind, &sites[i].frame_tex};
    for (int k = 0; k < 3; k++) {
        if (*all[k])
            free_job(all[k]);
        *all[k] = NULL;
    }
}

static int site_of(uint32_t id)
{
    int old = 0;
    for (int i = 0; i < SITES; i++) {
        if (sites[i].id == id + 1)
            return i;
        if (sites[i].seen < sites[old].seen)
            old = i;
    }
    sites[old].id = id + 1, sites[old].frame = 0, sites[old].seen = SDL_GetTicks();
    sites[old].done[0] = sites[old].done[1] = sites[old].reach = -1, sites[old].whole = false;
    sites[old].laid = -1, sites[old].framed = false;
    site_clear(old);
    return old;
}

static void add_sprite(GpuTex *target, GpuTex *tex, const Vertex *v, uint32_t n, const GpuState *st);

/* what was painted, into t if it has the size */
static GpuTex *wood_upload(GpuTex *t, Wood *o, const uint32_t *px, int page)
{
    const int w = o->W, h = o->H;
    uint32_t *out = wood_finish(o, px, page);
    if (!out)
        fatal("out of memory for a building site");
    if (t && (t->w != w || t->h != h))
        free_job(&t), t = NULL;
    if (!t)
        t = gpu_tex_new(w, h);
    gpu_tex_upload(t, out, 0, 0, w, h);
    free(out);
    return t;
}

/* the foundation and the scaffold behind the house; gone: how much of the foundation the house hides by now */
static void site_behind(GpuTex *target, float z, int place, float gone, const GpuState *st)
{
    const Plan *plan = sites[place].plan;
    const int w = sites[place].w, h = sites[place].h;
    const float reach = SDL_floorf(sites[place].reach / 3) * 3, snow = SDL_roundf(world_now.v[2][2] * 4) / 4;
    const float laid = SDL_floorf(sites[place].laid * 60) / 60, away = SDL_floorf(gone * 16) / 16;
    const bool stands = sites[place].rear.n > 1 && reach > 8, walls = plan && plan->walls > 2 && laid > 0 && away < 1;
    if (!stands && !walls)
        return;
    const uint32_t key = 1 + (uint32_t)SDL_max(reach, 0) + (uint32_t)(snow * 4) * 1024 + (uint32_t)(laid * 60) * 8192 + (uint32_t)(away * 16) * 1048576;
    if (sites[place].behind_key != key || !sites[place].behind) {
        Wood o = wood_new(w, h, snow);
        if (!o.deep || !o.c)
            fatal("out of memory for a scaffold");
        if (stands)
            wood_build(&o, &sites[place].rear, reach, sprite_now.id);
        if (walls)
            footing(&o, plan->wall, plan->walls, laid, away);
        sites[place].behind = wood_upload(sites[place].behind, &o, NULL, 0), sites[place].behind_key = key;
    }
    const GpuSprite was = sprite_now;
    sprite_now = (GpuSprite){.kind = SPRITE_PILE, .id = was.id, .dim = was.dim};
    GpuState plain = *st;
    plain.linear = true;
    const float edge = WOOD_EDGE * z, x0 = sites[place].x0 - edge, y0 = sites[place].y0 - edge, x1 = sites[place].x0 + (float)w * z + edge, y1 = sites[place].y0 + (float)h * z + edge;
    Vertex v[6];
    for (int i = 0; i < 6; i++) {
        const bool right = i == 1 || i == 3 || i == 4, low = i == 2 || i == 4 || i == 5;
        v[i] = (Vertex){right ? x1 : x0, low ? y1 : y0, 0, 1, 0xffffffffu, 0, right ? 1 : 0, low ? 1 : 0};
    }
    add_sprite(target, sites[place].behind, v, 6, &plain);
    sprite_now = was;
}

/* The scaffold of a site, up to the floor they build. It stands round the frame, so it stays where it is when the
 * walls come, and is painted again only when it has changed. */
static void scaffold(GpuTex *target, float z, int place, const GpuState *st)
{
    const uint32_t *px = sites[place].px;
    int page = sites[place].page, w = sites[place].w, h = sites[place].h;
    float x0 = sites[place].x0, y0 = sites[place].y0;
    const Side *side = &sites[place].front;
    uint32_t id = sprite_now.id;
    float reach = SDL_floorf(sites[place].reach / 3) * 3, snow = SDL_roundf(world_now.v[2][2] * 4) / 4;
    uint32_t key = 1 + (uint32_t)reach + (uint32_t)(snow * 4) * 4096 + (uint32_t)w * 65536;
    if (!side->n)
        return;
    if (sites[place].key != key || !sites[place].wood) {
        Wood o = wood_new(w, h, snow);
        if (!o.deep || !o.c)
            fatal("out of memory for a scaffold");
        wood_build(&o, side, reach, id);
        sites[place].wood = wood_upload(sites[place].wood, &o, px, page), sites[place].key = key;
        /* with the painted boom: the poles of the next picture may stand elsewhere, and the rope would hang from the air */
        sites[place].hoist = wood_hoist(side->p, side->n, reach, id, &sites[place].hoist_x, &sites[place].hoist_y, &sites[place].ground) >= 0;
    }
    static GpuTex *load, *rope;
    if (!rope) {
        Wood o = wood_new(4, ROPE_PIECE, 0);
        timber(&o, 2, -WOOD_EDGE, 1, 2, ROPE_PIECE + WOOD_EDGE, 1, 0.9f, ROPE, 1);
        rope = wood_upload(NULL, &o, NULL, 0);
    }
    if (!load) {
        Wood o = wood_new(TUB_W, TUB_H, 0);
        wood_tub(&o);
        load = wood_upload(NULL, &o, NULL, 0);
    }
    GpuSprite was = sprite_now;
    sprite_now = (GpuSprite){.kind = SPRITE_PILE, .id = was.id, .dim = was.dim};
    GpuState plain = *st;
    plain.linear = true;
    float edge = WOOD_EDGE * z;
    Vertex v[6];
#define QUAD(X0, Y0, X1, Y1, C) for (int i = 0; i < 6; i++) { bool right = i == 1 || i == 3 || i == 4, low = i == 2 || i == 4 || i == 5; \
        v[i] = (Vertex){right ? (X1) : (X0), low ? (Y1) : (Y0), 0, 1, (C), 0, right ? 1 : 0, low ? 1 : 0}; }
    QUAD(x0 - edge, y0 - edge, x0 + (float)w * z + edge, y0 + (float)h * z + edge, 0xffffffffu)
    add_sprite(target, sites[place].wood, v, 6, &plain);
    /* the hoist lifts what they need: up, a rest at the boards, down, a rest on the ground */
    if (sites[place].hoist) {
        float hx = sites[place].hoist_x, top = sites[place].hoist_y + 3.5f, t = world_now.v[0][0] * 0.45f + (float)(id % 7);
        float lift = SDL_clamp(0.5f - 0.85f * SDL_cosf(t), 0, 1), all = sites[place].ground - TUB_H + 3 - top, moves = lift > 0 && lift < 1;
        lift = lift * lift * (3 - 2 * lift);
        float long_ = SDL_max(9, all * (1 - 0.82f * lift)), sway = SDL_sinf(world_now.v[0][0] * 1.7f + (float)id) * (moves ? 0.9f : 0.4f) * (lift > 0 ? 1 : 0);
        float wide = (2 + WOOD_EDGE) * z, x = x0 + hx * z;
        QUAD(x - wide, y0 + top * z, x + wide, y0 + (top + long_ + 3) * z, 0xffffffffu)
        for (int i = 0; i < 6; i++) {
            bool low = v[i].v > 0.5f;
            v[i].x += low ? sway * z : 0;
            v[i].v = low ? (WOOD_EDGE + SDL_min(long_ + 3, ROPE_PIECE)) / (ROPE_PIECE + 2 * WOOD_EDGE) : (float)WOOD_EDGE / (ROPE_PIECE + 2 * WOOD_EDGE);
        }
        add_sprite(target, rope, v, 6, &plain);
        float lx = x + (sway - TUB_W / 2.0f - WOOD_EDGE) * z, ly = y0 + (top + long_ - WOOD_EDGE) * z;
        QUAD(lx, ly, lx + (TUB_W + 2 * WOOD_EDGE) * z, ly + (TUB_H + 2 * WOOD_EDGE) * z, 0xffffffffu)
        add_sprite(target, load, v, 6, &plain);
    }
#undef QUAD
    sprite_now = was;
}

/* the roof's timber of a house with a plan, before the game's frame and behind the stones and tiles */
static void house_frame(GpuTex *target, const Pieces *pieces, float set, float z, float x0, float y0, int place, const GpuState *st)
{
    float now = SDL_floorf(set * 4) / 4, snow = SDL_roundf(world_now.v[2][2] * 4) / 4;
    /* another house may stand under the same number after a game was loaded */
    uint32_t key = (1 + (uint32_t)(now * 4) + (uint32_t)(snow * 4) * 65536) ^ (uint32_t)((uintptr_t)pieces->plan >> 4) * 2654435761u;
    if (now <= pieces->turn[0] || now >= (float)pieces->n)
        return;
    if (sites[place].frame_key != key || !sites[place].frame_tex) {
        Wood o = wood_new(pieces->w, pieces->h, snow);
        if (!o.deep || !o.c)
            fatal("out of memory for a house");
        float wood[3];
        frame_wood(sites[place].px, sites[place].page, sites[place].w, sites[place].h, wood);
        const Frame frame = {sites[place].px, sites[place].page, sites[place].w, sites[place].h};
        house_timber(&o, pieces->plan, &frame, pieces->turn, now, wood, NULL);
        sites[place].frame_tex = wood_upload(sites[place].frame_tex, &o, NULL, 0), sites[place].frame_key = key;
    }
    GpuSprite was = sprite_now;
    sprite_now = (GpuSprite){.kind = SPRITE_PILE, .id = was.id, .dim = was.dim};
    GpuState plain = *st;
    plain.linear = true;
    float edge = WOOD_EDGE * z;
    Vertex v[6];
    for (int i = 0; i < 6; i++) {
        bool right = i == 1 || i == 3 || i == 4, low = i == 2 || i == 4 || i == 5;
        v[i] = (Vertex){right ? x0 + (float)pieces->w * z + edge : x0 - edge, low ? y0 + (float)pieces->h * z + edge : y0 - edge, 0, 1, 0xffffffffu, 0, right ? 1 : 0, low ? 1 : 0};
    }
    add_sprite(target, sites[place].frame_tex, v, 6, &plain);
    sprite_now = was;
}

/* the scaffold on its way up or down */
static void wood_moves(int place, float to)
{
    float *reach = &sites[place].reach, most = sites[place].passed * SDL_max(to > *reach ? 26 : 40, fabsf(to - *reach) * 0.4f);
    *reach = *reach < 0 || sites[place].passed > 2 ? to : *reach + SDL_clamp(to - *reach, -most, most);
}

/* The foundation and the scaffold come before the house: they take the first half of the time the game gives the frame.
 * Returns how far the frame is, which waits until all of the scaffold stands. */
static float site_begins(int i, float to)
{
    const float past = sites[i].passed, want = site_footing(to);
    float *laid = &sites[i].laid;
    if (past > 2)       /* not in view for long, or from another game: it stands as far as the work is */
        *laid = sites[i].reach = -1, sites[i].whole = false;
    *laid = *laid < 0 ? want : SDL_max(*laid, SDL_min(want, *laid + past * 0.5f));
    if (!sites[i].front.n)
        return to;
    const float top = sites[i].high + 16;
    if (!sites[i].whole)
        wood_moves(i, *laid < 1 ? SDL_max(sites[i].reach, 0) : SDL_max(sites[i].reach, site_scaffold(to) * top));
    return sites[i].whole || sites[i].reach >= top - 1 ? site_frame(to) : 0;
}

static bool again;      /* a picture of this frame, drawn once more */

static void add_sprite(GpuTex *target, GpuTex *tex, const Vertex *v, uint32_t n, const GpuState *st)
{
    if (sprite_now.hidden)
        return;
    float u0 = v[0].u, u1 = u0, v0 = v[0].v, v1 = v0, x0 = v[0].x, x1 = x0, y0 = v[0].y, y1 = y0;
    for (uint32_t i = 1; i < n; i++) {
        u0 = SDL_min(u0, v[i].u), u1 = SDL_max(u1, v[i].u), v0 = SDL_min(v0, v[i].v), v1 = SDL_max(v1, v[i].v);
        x0 = SDL_min(x0, v[i].x), x1 = SDL_max(x1, v[i].x), y0 = SDL_min(y0, v[i].y), y1 = SDL_max(y1, v[i].y);
    }
    const SharpPic *pic = NULL;
    int sx = (int)SDL_roundf(u0 * (float)tex->w), sy = (int)SDL_roundf(v0 * (float)tex->h);
    int sw = (int)SDL_roundf(u1 * (float)tex->w) - sx, sh = (int)SDL_roundf(v1 * (float)tex->h) - sy;
    float zoom = world_now.v[0][1], left = world_now.v[1][0], top = world_now.v[1][1];
    const Pieces *pieces = NULL;
    float set = 0, done = 1, scale = (y1 - y0) / (float)SDL_max(sh, 1);
    Vertex full[6];
    int site = sprite_now.site, part = 0, place = -1, rest = -1;
    if (site && (!tex->sheet || again || sh > site || sy + sh < site || sw < 20))
        site = 0;
    if (site) {
        place = site_of(sprite_now.id);
        part = sites[place].frame == world_frame;
        if (!part) {
            uint64_t t = SDL_GetTicks();
            sites[place].passed = (float)(t - sites[place].seen) / 1000, sites[place].seen = t;
            if (sites[place].frame + 1 < world_frame)
                sites[place].done[1] = -1, sites[place].near_end = sites[place].walls = 0, sites[place].whole = false;
        }
        sites[place].frame = world_frame;
        float to = (float)sh / (float)site;
        sy += sh - site, sh = site;
        const uint32_t *px = tex->sheet->px + sy * tex->w + sx;
        const Plan *plan = plan_of((int)sprite_now.species, sw, sh);
        pieces = pieces_of(px, tex->w, sw, sh, plan, !part);
        y0 = y1 - (float)site * scale;
        if (!part) {
            sites[place].px = px, sites[place].page = tex->w, sites[place].x0 = x0, sites[place].y0 = y0;
            if (sites[place].w != sw || sites[place].h != sh || sites[place].plan != plan || !sites[place].high) {
                sites[place].w = sw, sites[place].h = sh, sites[place].plan = plan, sites[place].behind_key = 0;
                wood_sides(plan, px, tex->w, sw, sh, &sites[place].front, &sites[place].rear);
                sites[place].high = SDL_max(1, SDL_max(side_high(&sites[place].front), side_high(&sites[place].rear)));
            }
            to = site_begins(place, to);
        } else if (!sites[place].framed)
            to = 0;     /* the walls wait for the frame */
        set = grows(place, part, to, pieces), done = set / (float)SDL_max(pieces->n, 1);
        /* what sticks out of the frame beyond the finished house is taken down with the last pieces */
        if (!part)
            sites[place].framed = done >= 1;
        if (part)
            sites[place].near_end = SDL_clamp(done * 16 - 15, 0, 1), sites[place].whole = done >= 1;
        else
            set *= 1 - sites[place].near_end;
        v0 = v1 - (float)site / (float)tex->h;
        if (!part && sites[place].front.n)
            site_behind(target, scale, place, SDL_clamp((sites[place].walls - 0.1f) / 0.3f, 0, 1), st);
        if (part)
            sites[place].walls = done;
        if (part && pieces->plan)
            house_frame(target, pieces, set, scale, x0, y0, place, st);
        for (int i = 0; i < 6; i++) {
            bool right = i == 1 || i == 3 || i == 4, low = i == 2 || i == 4 || i == 5;
            full[i] = v[0];
            full[i].x = right ? x1 : x0, full[i].y = low ? y1 : y0, full[i].u = right ? u1 : u0, full[i].v = low ? v1 : v0;
        }
        v = full, n = 6;
    } else if (sprite_now.kind == SPRITE_BUILDING && tex->sheet && sw >= 20 && !again) {
        /* the house is finished: what is left of its scaffold is taken down round it */
        for (int i = 0; i < SITES; i++) {
            if (sites[i].id != sprite_now.id + 1 || sites[i].w != sw || sites[i].h != sh || sites[i].reach <= 8 || sites[i].frame == world_frame)
                continue;
            uint64_t t = SDL_GetTicks();
            sites[i].passed = sites[i].frame + 2 < world_frame ? 99 : (float)(t - sites[i].seen) / 1000, sites[i].seen = t, sites[i].frame = world_frame;
            wood_moves(i, 0);
            sites[i].px = tex->sheet->px + sy * tex->w + sx, sites[i].page = tex->w, sites[i].x0 = x0, sites[i].y0 = y0;
            if (sites[i].reach > 8)
                rest = i, site_behind(target, scale, i, 1, st);
            else
                site_clear(i);
        }
    }
    int k = (sprite_now.kind == SPRITE_BUILDING || sprite_now.kind == SPRITE_TREE) && n == 6 && tex->sheet ? still_of(sprite_now.id, sw, sh) : -1;
    if (k < 0 && sprite_now.kind == SPRITE_BUILDING && n == 6 && tex->sheet)
        k = still_of(sprite_now.id + 0x10000, sw, sh);
    /* A tree keeps the picture it had first, as long as it is no other size: the wind is world.metal's, and
     * snow and bare boughs differ in every step of the game's own swaying. */
    bool kept_tree = k >= 0 && sprite_now.kind == SPRITE_TREE && (sprite_now.sway > 0 || world_now.v[2][2] > 0) && stills[k].pic &&
                     fabsf((x0 - left) / zoom - stills[k].x) < 12 && fabsf((y0 - top) / zoom - stills[k].y) < 12 &&
                     sharp_still(stills[k].pic, stills[k].key, NULL, 0) &&   /* before a look inside: it may be freed */
                     abs(stills[k].pic->w - sw) <= 6 && abs(stills[k].pic->h - sh) <= 6;
    /* walls that rise in a scaffold: cut anew at every step, so they stay as the game has them, without snow */
    bool rising = (sprite_now.kind == SPRITE_BUILDING || sprite_now.kind == SPRITE_PILE) && n != 6;
    /* An effect such as the cloud of a house torn down plays once: each of its pictures would be seen in the game's own
     * form first and in the sharp one a moment later. Only the small ones, birds, come round again. */
    bool once = sprite_now.kind == SPRITE_PILE && sprite_now.species == EFFECT && sw * sh > 40 * 40;
    if (sprite_now.kind && sprite_now.kind < SPRITE_OWN && tex->sheet && !kept_tree && !rising && !once)
    {
        const float *e = sprite_now.sails, sails[5] = {(e[0] - x0) / zoom, (e[1] - y0) / zoom, e[2], e[3], e[4]};
        pic = sharp_pic(tex->sheet, sx, sy, sx + sw, sy + sh, site && part ? SPRITE_BUILDING : sprite_now.kind, sprite_now.species + (site && !part ? FRAMEWORK : 0), e[2] > 0 ? sails : NULL);
    }
    const uint32_t *grid = pic ? pic->tiles : NULL;
    Vertex old[6];
    bool standing = false;
    if (k >= 0 && sprite_now.kind == SPRITE_BUILDING) {
        int lack = 0;
        for (int i = 0; grid && i < SHARP_TILES; i++)
            lack += grid[i] == 1;
        /* the number may be another house's by now */
        bool old_one = stills[k].pic && fabsf((x0 - left) / zoom - stills[k].x) < 64 && fabsf((y0 - top) / zoom - stills[k].y) < 64;
        if (old_one && !sharp_still(stills[k].pic, stills[k].key, stills[k].tiled ? stills[k].tiles : NULL, stills[k].written)) {
            int others = 0;
            for (int i = 0; stills[k].tiled && i < SHARP_TILES; i++)
                others += stills[k].tiles[i] > 1;
            /* without its tiles it is the house as first seen, which may be a building site */
            old_one = stills[k].tiled && sharp_still(stills[k].pic, stills[k].key, NULL, 0) &&
                      others * 4 < (stills[k].pic->w + 31) / 32 * ((stills[k].pic->h + 31) / 32);
            stills[k].tiled = false;
        }
        /* just come into view it is drawn as it was first seen where tiles are not there yet, and stays so
         * until all are: else it would change between that and the coarse picture with every step */
        bool calm = lack && !old_one;
        /* A worker who steps out makes the picture of a mill larger: another one, which the old one stands in
         * for from the same corner. Its sails turn all the same, as the game has them. */
        static uint32_t turning[SHARP_TILES];
        bool corner = old_one && fabsf((x0 - left) / zoom - stills[k].x) < 0.6f && fabsf((y0 - top) / zoom - stills[k].y) < 0.6f;
        if (!pic && corner && stills[k].pic->sails) {
            for (int i = 0; i < SHARP_TILES; i++)
                turning[i] = stills[k].pic->sails[i] ? 1 : stills[k].tiled ? stills[k].tiles[i] : 0;
            pic = stills[k].pic, grid = turning, standing = true;
            x1 = x0 + stills[k].w * zoom, y1 = y0 + stills[k].h * zoom;
        } else if (pic && (!lack || calm)) {
            stills[k].pic = pic, stills[k].key = pic->key, stills[k].written = pic->written;
            stills[k].x = (x0 - left) / zoom, stills[k].y = (y0 - top) / zoom, stills[k].w = (x1 - x0) / zoom, stills[k].h = (y1 - y0) / zoom;
            stills[k].tiled = grid != NULL;
            for (int i = 0; grid && i < SHARP_TILES; i++)
                stills[k].tiles[i] = grid[i] == 1 ? 0 : grid[i];
            if (calm)
                grid = stills[k].tiles;
        } else if (old_one) {
            pic = stills[k].pic, grid = stills[k].tiled ? stills[k].tiles : NULL;
            x0 = SDL_roundf((stills[k].x * zoom + left) * 16) / 16, y0 = SDL_roundf((stills[k].y * zoom + top) * 16) / 16;
            x1 = x0 + stills[k].w * zoom, y1 = y0 + stills[k].h * zoom;
            standing = true;
        }
    } else if (n == 6 && tex->sheet && sw > 0 && sh > 0 && (sprite_now.kind == SPRITE_TREE || sprite_now.kind == SPRITE_DECO ||
               sprite_now.kind == SPRITE_PLANT || sprite_now.kind == SPRITE_STONE)) {
        const SharpPic *other = kept_tree ? NULL : like_it(pic, sw, sh);
        if (k >= 0 && pic) {
            stills[k].pic = pic, stills[k].key = pic->key;
            stills[k].x = (x0 - left) / zoom, stills[k].y = (y0 - top) / zoom, stills[k].w = (x1 - x0) / zoom, stills[k].h = (y1 - y0) / zoom;
        } else if (kept_tree) {
            pic = stills[k].pic, standing = true;
            x0 = SDL_roundf((stills[k].x * zoom + left) * 16) / 16, y0 = SDL_roundf((stills[k].y * zoom + top) * 16) / 16;
            x1 = x0 + stills[k].w * zoom, y1 = y0 + stills[k].h * zoom;
        } else if (!pic && other) {
            float zx = (x1 - x0) / (float)sw, zy = (y1 - y0) / (float)sh;
            pic = other, standing = true;       /* on the same foot */
            x0 = SDL_roundf((x0 + x1 - (float)pic->w * zx) / 2), x1 = x0 + (float)pic->w * zx, y0 = y1 - (float)pic->h * zy;
        }
    }
    if (standing) {
        /* from the same corner: the game's quads lie half a texel aside, and without that a house turns soft */
        float um = (u0 + u1) / 2, vm = (v0 + v1) / 2;
        sw = pic->w, sh = pic->h;
        memcpy(old, v, sizeof old);
        for (int i = 0; i < 6; i++) {
            bool right = old[i].u > um, low = old[i].v > vm;
            old[i].x = right ? x1 : x0, old[i].y = low ? y1 : y0;
            old[i].u = u0 + (right ? (float)sw / (float)tex->w : 0), old[i].v = v0 + (low ? (float)sh / (float)tex->h : 0);
        }
        u1 = u0 + (float)sw / (float)tex->w;
    }
    if (sprite_now.kind) {
        last_pic = pic;
        last_rect[0] = x0, last_rect[1] = y0, last_rect[2] = x1, last_rect[3] = y1;
        last_drawn.target = n == 6 ? target : NULL, last_drawn.tex = tex, last_drawn.st = *st, last_drawn.sprite = sprite_now;
        if (n == 6)
            memcpy(last_drawn.v, v, sizeof last_drawn.v);
    }
    if (standing)
        v = old;
    Vertex wide[6];
    float room = pic && sprite_now.sway > 0 ? SDL_ceilf(sprite_now.sway) + 1 : 0;
    if (room > 0 && n == 6 && u1 > u0) {
        /* room at both sides for a top that moves */
        float px = (x1 - x0) / (float)sw * room, pu = (u1 - u0) / (float)sw * room;
        memcpy(wide, v, sizeof wide);
        for (int i = 0; i < 6; i++) {
            bool right = wide[i].u > (u0 + u1) / 2;
            wide[i].x += right ? px : -px;
            wide[i].u += right ? pu : -pu;
        }
        v = wide;
    }
    const SharpPic *shape = pic ? pic : n == 6 && tex->sheet && sw > 0 && sh > 0 ? plain_pic(tex, sx, sy, sw, sh, sprite_now.kind) : NULL;
    bool casts = shape && shape->bottom && CASTS(shape->kind) && world_now.v[7][3] > 0;
    if (casts) {
        /* a worker before the house changes its picture at every step: its shadow stays */
        const SharpPic *one = shape->shade && shape->shade->hd && shape->shade->bottom ? shape->shade : shape;
        float zx = (x1 - x0) / (float)shape->w, zy = (y1 - y0) / (float)shape->h, at = x0 + (float)(one == shape ? 0 : shape->shade_off) * zx;
        cast_shadow(one, at, y0, at + (float)one->w * zx, y0 + (float)one->h * zy, site ? done * (float)sh : (float)sh);
    }
    /* the ball where one can build is too small to be made larger: world.metal draws one of its colour */
    bool ball = sprite_now.mark && sw == 12 && sh == 12 && tex->sheet && patch_on(P_SHARP_PIXELS);
    float tint[4] = {0, 0, 0, 1}, most = 0;
    for (int i = 0; ball && i < 144; i++) {
        uint32_t c = tex->sheet->px[(sy + i / 12) * tex->w + sx + i % 12];
        float r = (float)(c & 255) / 255, g = (float)(c >> 8 & 255) / 255, b = (float)(c >> 16 & 255) / 255;
        float full = SDL_max(r, SDL_max(g, b)) - SDL_min(r, SDL_min(g, b));
        if (c >> 24 > 200 && full > most)
            most = full, tint[0] = r, tint[1] = g, tint[2] = b;
    }
    if (ball)
        pic = NULL;
    /* a finished sharp picture needs nothing of the game's own */
    bool own = !pic || site;            /* the painted shadow of a site is read from it */
    for (int i = 0; grid && i < SHARP_TILES; i++)
        own |= grid[i] == 1;
    int at[2];
    static Vertex moved[64];
    GpuTex *page = own && n <= SDL_arraysize(moved) ? own_place(tex->sheet, sx, sy, sw, sh, at) : NULL;
    if (page) {
        memcpy(moved, v, n * sizeof *v);
        for (uint32_t i = 0; i < n; i++) {
            moved[i].u = (moved[i].u * (float)tex->w + (float)(at[0] - sx)) / OWN_PAGE;
            moved[i].v = (moved[i].v * (float)tex->h + (float)(at[1] - sy)) / OWN_PAGE;
        }
        v = moved, tex = page, sx = at[0], sy = at[1];
    }
    if (own) {
        bring(tex);
        read_part(tex, v, n);
    }
    Draw *d = put_draw(target, tex, st, v, n);
    d->how = DRAW_SPRITE;
    d->pass = grid ? 2 : pic ? 1 : 0;
    d->glow = world_glow;
    d->more[0] = pic ? pic->hd : white;
    d->more[1] = pic && pic->snow ? pic->snow : white;
    d->more[2] = grid && pic->tiles_hd ? pic->tiles_hd : white;
    d->more[3] = grid && pic->tiles_snow ? pic->tiles_snow : white;
    d->more[4] = pieces ? pieces->tex : white;
    d->more[4]->used_in = d->more[2]->used_in = d->more[3]->used_in = d->more[0]->used_in = d->more[1]->used_in = world_glow->used_in = batch;
    const float *turn = sprite_now.sails;
    float e[7][4] = {
        {st->flat ? 1.0f : 0.0f, st->specular ? 1.0f : 0.0f, st->linear && patch_on(P_FINE_FILTER) ? 1.0f : 0.0f,
         st->blend && patch_on(P_SMOOTH_FIGURES) ? 1.0f : 0.0f},
        {(float)sx, (float)sy, (float)sw, (float)sh},
        {pic ? (float)pic->x : 0, pic ? (float)pic->y : 0, pic ? 1.0f : 0.0f, pic && pic->snow ? 1.0f : 0.0f},
        {(float)(sprite_now.kind == SPRITE_TREE && CONIFER(sprite_now.species) ? SPRITE_CONIFER : rising ? SPRITE_SETTLER : sprite_now.kind), (float)(sprite_now.id % 4096), sprite_now.sway, sprite_now.value},
        {(turn[0] - x0) / zoom, (turn[1] - y0) / zoom, turn[2], turn[3]}, {turn[4], casts ? 1.0f : 0.0f, sprite_now.kind == SPRITE_BUILDING ? (float)(pic ? pic->ax : 0) : sprite_now.wave, sprite_now.dim},
        {0, set, 0, site ? 2.0f : 0.0f},
    };
    if (ball)
        memcpy(e[6], tint, sizeof tint);
    d->extra = add_extra(e, 7);
    d->tiles = grid ? add_extra(grid, SHARP_TILES / 4) + 1 : 0;
    if (site) {
        if (!part && sites[place].whole)
            wood_moves(place, 0);
        /* once there are walls it goes before them, not before the frame alone */
        if (sites[place].reach > 8 && (part || sites[place].done[1] < 0))
            scaffold(target, scale, place, st);
    } else if (rest >= 0) {
        /* the lights and the archway of the finished house belong to its picture, not to the scaffold's */
        const SharpPic *house = last_pic;
        const __typeof__(last_drawn) drawn = last_drawn;
        float rect[4];
        memcpy(rect, last_rect, sizeof rect);
        scaffold(target, scale, rest, st);
        last_pic = house, last_drawn = drawn;
        memcpy(last_rect, rect, sizeof rect);
    }
}

typedef struct { GpuTex *target, *tex; GpuState st; uint32_t n; _Alignas(16) Vertex v[]; } Triangles;

static void triangles_job(void *args)
{
    const Triangles *t = args;
    gpu_draw_tl(t->target, t->tex, t->v, t->n, &t->st);
}

void gpu_draw_tl(GpuTex *target, GpuTex *tex, const void *vertices, uint32_t n, const GpuState *st)
{
    if (!n)
        return;
    if (!draw_here()) {
        Triangles *t = draw_room(triangles_job, sizeof *t + n * sizeof(Vertex));
        *t = (Triangles){target, tex, *st, n};
        memcpy(t->v, vertices, n * sizeof(Vertex));
        draw_post();
        return;
    }
    if (target == world_target) {
        add_sprite(target, tex ? tex : white, vertices, n, st);
        return;
    }
    if (tex && tex->sheet && st->wrap) {
        /* the landscape */
        const SharpPic *pic = sharp_pic(tex->sheet, 0, 0, tex->w, tex->h, SPRITE_GROUND, 0, NULL);
        if (pic) {
            GpuState clean = *st;
            clean.linear = clean.pixels = true;
            add_draw(target, pic->hd, &clean, vertices, n);
            return;
        }
    }
    add_draw(target, tex ? tex : white, st, vertices, n);
}

typedef struct { GpuTex *target, *glow; GpuWorld w; } Begin;
static void begin_job(void *args) { gpu_world_begin(((Begin *)args)->target, ((Begin *)args)->glow, &((Begin *)args)->w); }

void gpu_world_begin(GpuTex *target, GpuTex *glow, const GpuWorld *w)
{
    if (!draw_here()) {
        draw_later(begin_job, &(Begin){target, glow, *w}, sizeof(Begin));
        return;
    }
    gpu_tex_clear(glow);
    gpu_world_mesh(glow, NULL, 0);
    world_target = target;
    world_glow = glow;
    world_now = *w;
    world_frame++;
    own_page = own_x = own_y = own_row = 0, own_round++;
    nkept = 0;
    nshades = 0;
    last_drawn.target = NULL;
    sprite_now = (GpuSprite){0};
}

static void end_job(void *args)
{
    (void)args;
    world_target = NULL;
}
void gpu_world_end(void) { draw_later(end_job, &(int){0}, sizeof(int)); }

static void sprite_job(void *args) { gpu_world_sprite(args); }

void gpu_world_sprite(const GpuSprite *s)
{
    if (!draw_here()) {
        draw_later(sprite_job, s ? s : &(GpuSprite){0}, sizeof *s);
        return;
    }
    sprite_now = s ? *s : (GpuSprite){0};
    last_pic = NULL;
    last_rect[0] = last_rect[2] = 0;
}

const SharpPic *gpu_world_last(float rect[4])
{
    memcpy(rect, last_rect, sizeof last_rect);
    return last_pic;
}

int gpu_world_keep(void)
{
    if (nkept == KEPT || !last_drawn.target)
        return -1;
    kept[nkept] = last_drawn;
    return nkept++;
}

void gpu_world_again(int i, const int scissor[4])
{
    if (i < 0 || i >= nkept)
        return;
    GpuState st = kept[i].st;
    int x0 = SDL_max(st.scissor[0], scissor[0]), y0 = SDL_max(st.scissor[1], scissor[1]);
    int x1 = SDL_min(st.scissor[0] + st.scissor[2], scissor[0] + scissor[2]), y1 = SDL_min(st.scissor[1] + st.scissor[3], scissor[1] + scissor[3]);
    if (x1 <= x0 || y1 <= y0)
        return;
    st.scissor[0] = x0, st.scissor[1] = y0, st.scissor[2] = x1 - x0, st.scissor[3] = y1 - y0;
    sprite_now = kept[i].sprite;
    again = true;
    add_sprite(kept[i].target, kept[i].tex, kept[i].v, 6, &st);
    again = false;
}

typedef struct { GpuTex *target; uint32_t n; _Alignas(16) Vertex v[]; } Spots;
static void spots_job(void *args) { gpu_world_mesh(((Spots *)args)->target, ((Spots *)args)->v, ((Spots *)args)->n); }

void gpu_world_mesh(GpuTex *target, const void *vertices, uint32_t n)
{
    if (!draw_here()) {
        Spots *s = draw_room(spots_job, sizeof *s + n * sizeof(Vertex));
        *s = (Spots){target, n};
        if (n)
            memcpy(s->v, vertices, n * sizeof(Vertex));
        draw_post();
        return;
    }
    static const Vertex none[3];    /* a clear happens in the first pass that draws: nothing to draw is a draw too */
    GpuState st = {.scissor = {0, 0, target->w, target->h}};
    if (n || !target->cleared)
        add_draw(target, white, &st, n ? vertices : none, n ? n : 3)->how = DRAW_LIGHT;
}

/* the net's triangles, the same as long as it has as many corners */
static void weave(int cols, int rows)
{
    if (net)
        SDL_ReleaseGPUBuffer(device, net);
    Uint32 size = (Uint32)((cols - 1) * (rows - 1) * 6) * 4;
    SDL_GPUBufferCreateInfo bi = {.usage = SDL_GPU_BUFFERUSAGE_INDEX, .size = size};
    SDL_GPUTransferBufferCreateInfo ti = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = size};
    SDL_GPUTransferBuffer *way = SDL_CreateGPUTransferBuffer(device, &ti);
    uint32_t *at = way ? SDL_MapGPUTransferBuffer(device, way, false) : NULL;
    SDL_GPUCommandBuffer *first = SDL_AcquireGPUCommandBuffer(device);
    if (!(net = SDL_CreateGPUBuffer(device, &bi)) || !at || !first)
        fatal("GPU buffer for the ground: %s", SDL_GetError());
    for (int y = 1; y < rows; y++)
        for (int x = 0; x + 1 < cols; x++) {
            /* the last of an even row has nothing above its right end: triangles of no size */
            int over = x + !(y & 1);
            uint32_t a = (uint32_t)(y * cols + x), up = (uint32_t)((y - 1) * cols + over);
            const uint32_t two[6] = {up, a, a + 1, up, a + 1, up + 1}, none[6] = {a, a, a, a, a, a};
            memcpy(at, over + 1 < cols ? two : none, sizeof two), at += 6;
        }
    SDL_UnmapGPUTransferBuffer(device, way);
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(first);
    SDL_UploadToGPUBuffer(cp, &(SDL_GPUTransferBufferLocation){way, 0}, &(SDL_GPUBufferRegion){net, 0, size}, false);
    SDL_EndGPUCopyPass(cp);
    if (!SDL_SubmitGPUCommandBuffer(first))
        fatal("GPU submit: %s", SDL_GetError());
    SDL_ReleaseGPUTransferBuffer(device, way);
    net_cols = cols, net_rows = rows;
}

typedef struct { GpuTex *target[3]; GpuCorner *corners; int cols, rows; } Net;
static void net_job(void *args) { gpu_world_grid(((Net *)args)->target, ((Net *)args)->corners, ((Net *)args)->cols, ((Net *)args)->rows); }

void gpu_world_grid(GpuTex *const target[3], GpuCorner *corners, int cols, int rows)
{
    if (!draw_here()) {
        draw_later(net_job, &(Net){{target[0], target[1], target[2]}, corners, cols, rows}, sizeof(Net));
        return;
    }
    SDL_COMPILE_TIME_ASSERT(corner, sizeof(GpuCorner) == sizeof(Vertex));
    if (cols != net_cols || rows > net_rows) {
        record();       /* what is waiting still means the old one */
        weave(cols, rows);
    }
    uint32_t n = (uint32_t)(cols * rows), first = nverts;
    verts = grow(verts, &cap_verts, nverts + n, sizeof *verts);
    for (int i = 0; i < 3; i++) {
        GpuState st = {.scissor = {0, 0, target[i]->w, target[i]->h}};
        Draw *d = put_draw(target[i], white, &st, NULL, 0);
        d->how = DRAW_MASK, d->pass = i, d->first = first, d->count = (uint32_t)((cols - 1) * (rows - 1) * 6);
    }
    memcpy(verts + first, corners, n * sizeof *corners);
    nverts += n;
    free(corners);
}

/* a quad over target pixels x0..x1, y0..y1, texels u0..u1, v0..v1; the corners sit half
 * a pixel up and left, where Direct3D 7 puts pixel edges (tl.vert) */
static Draw *quad(GpuTex *target, GpuTex *tex, const GpuState *st, float x0, float y0, float x1, float y1, float u0,
                 float v0, float u1, float v1, uint32_t color)
{
    x0 -= 0.5f, y0 -= 0.5f, x1 -= 0.5f, y1 -= 0.5f;
    Vertex q[6] = {
        {x0, y0, 0, 1, color, 0, u0, v0}, {x1, y0, 0, 1, color, 0, u1, v0}, {x0, y1, 0, 1, color, 0, u0, v1},
        {x1, y0, 0, 1, color, 0, u1, v0}, {x1, y1, 0, 1, color, 0, u1, v1}, {x0, y1, 0, 1, color, 0, u0, v1},
    };
    return add_draw(target, tex, st, q, 6);
}

typedef struct { int which; GpuTex *target, *tex[5]; GpuWorld w; int scissor[4]; } Pass;

static void pass_job(void *args)
{
    const Pass *p = args;
    gpu_world_pass(p->which, p->target, p->tex, &p->w, p->scissor);
}

void gpu_world_pass(int which, GpuTex *target, GpuTex *const tex[5], const GpuWorld *w, const int scissor[4])
{
    if (!draw_here()) {
        Pass p = {.which = which, .target = target, .w = *w};
        memcpy(p.tex, tex, sizeof p.tex);
        memcpy(p.scissor, scissor, sizeof p.scissor);
        draw_later(pass_job, &p, sizeof p);
        return;
    }
    GpuState st = {.scissor = {scissor[0], scissor[1], scissor[2], scissor[3]}};
    Draw *d = quad(target, tex[0], &st, 0, 0, (float)target->w, (float)target->h, 0, 0, 1, 1, 0xffffffffu);
    d->how = DRAW_PASS;
    d->pass = which;
    for (int i = 0; i < 4; i++) {
        d->more[i] = tex[i + 1] ? tex[i + 1] : white;
        d->more[i]->used_in = batch;
    }
    d->extra = add_extra(w, 12);
}

typedef struct { GpuTex *target, *src; int to[4], from[4]; uint32_t bgra; bool keyed; } Copy;

static void copy_job(void *args)
{
    const Copy *c = args;
    if (c->src)
        gpu_blit(c->target, c->to[0], c->to[1], c->to[2], c->to[3], c->src, c->from[0], c->from[1], c->from[2], c->from[3], c->keyed);
    else
        gpu_fill(c->target, c->to[0], c->to[1], c->to[2], c->to[3], c->bgra);
}

void gpu_fill(GpuTex *target, int x0, int y0, int x1, int y1, uint32_t bgra)
{
    if (!draw_here()) {
        draw_later(copy_job, &(Copy){.target = target, .to = {x0, y0, x1, y1}, .bgra = bgra}, sizeof(Copy));
        return;
    }
    GpuState st = {.blend = false, .scissor = {x0, y0, x1 - x0, y1 - y0}};
    quad(target, white, &st, (float)x0, (float)y0, (float)x1, (float)y1, 0, 0, 1, 1, bgra);
}

void gpu_blit(GpuTex *target, int dx0, int dy0, int dx1, int dy1, GpuTex *src, int sx0, int sy0, int sx1, int sy1,
              bool keyed)
{
    if (!draw_here()) {
        draw_later(copy_job, &(Copy){target, src, {dx0, dy0, dx1, dy1}, {sx0, sy0, sx1, sy1}, .keyed = keyed}, sizeof(Copy));
        return;
    }
    /* nearest texels, so a colour key's alpha 0 never bleeds into its
     * neighbours; with a key, blending drops the keyed texels */
    GpuState st = {.blend = keyed, .scissor = {dx0, dy0, dx1 - dx0, dy1 - dy0}};
    quad(target, src, &st, (float)dx0, (float)dy0, (float)dx1, (float)dy1, (float)sx0 / (float)src->w,
         (float)sy0 / (float)src->h, (float)sx1 / (float)src->w, (float)sy1 / (float)src->h, 0xffffffffu);
}

/* Records the waiting uploads and draws, a copy pass and then a render pass per target;
 * nothing is submitted, and a later upload of a texture cannot reach earlier draws. */
static SDL_GPUCommandBuffer *cmd;
static SDL_GPUTransferBuffer *tbuf;
static uint32_t tcap, toff, voff;

static void record(void)
{
    if (!ndraws && !nuploads)
        return;
    if (!cmd && !(cmd = SDL_AcquireGPUCommandBuffer(device)))
        fatal("GPU command buffer: %s", SDL_GetError());
    uint32_t vbytes = nverts * (uint32_t)sizeof *verts, tbytes = vbytes;
    for (uint32_t i = 0; i < nuploads; i++)
        tbytes += (uint32_t)(uploads[i].w * uploads[i].h * 4);
    if (voff + vbytes > vbuf_bytes) {
        /* a bigger buffer; the old one lives on until the card is done */
        if (vbuf)
            SDL_ReleaseGPUBuffer(device, vbuf);
        vbuf_bytes = (voff + vbytes) * 2 > (4u << 20) ? (voff + vbytes) * 2 : (4u << 20);
        SDL_GPUBufferCreateInfo bi = {.usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = vbuf_bytes};
        if (!(vbuf = SDL_CreateGPUBuffer(device, &bi)))
            fatal("GPU vertex buffer: %s", SDL_GetError());
        voff = 0;
    }
    bool cycle_t = toff == 0;
    if (toff + tbytes > tcap) {
        if (tbuf)
            SDL_ReleaseGPUTransferBuffer(device, tbuf);
        tcap = tbytes > (16u << 20) ? tbytes : (16u << 20);
        SDL_GPUTransferBufferCreateInfo ti = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = tcap};
        if (!(tbuf = SDL_CreateGPUTransferBuffer(device, &ti)))
            fatal("GPU transfer buffer: %s", SDL_GetError());
        toff = 0;
        cycle_t = false;
    }
    /* the first use in a frame takes fresh memory if the card still reads
     * last frame's */
    uint8_t *map = SDL_MapGPUTransferBuffer(device, tbuf, cycle_t);
    uint32_t off = toff;
    memcpy(map + off, verts, vbytes);
    off += vbytes;
    for (uint32_t i = 0; i < nuploads; i++) {
        size_t n = (size_t)uploads[i].w * uploads[i].h * 4;
        memcpy(map + off, uploads[i].pixels, n);
        off += (uint32_t)n;
    }
    SDL_UnmapGPUTransferBuffer(device, tbuf);
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
    if (vbytes) {
        SDL_GPUTransferBufferLocation src = {tbuf, toff};
        SDL_GPUBufferRegion dst = {vbuf, voff, vbytes};
        SDL_UploadToGPUBuffer(cp, &src, &dst, voff == 0);
    }
    off = toff + vbytes;
    for (uint32_t i = 0; i < nuploads; i++) {
        Upload *u = &uploads[i];
        SDL_GPUTextureTransferInfo src = {.transfer_buffer = tbuf, .offset = off, .pixels_per_row = (Uint32)u->w,
                                          .rows_per_layer = (Uint32)u->h};
        SDL_GPUTextureRegion dst = {.texture = u->tex->tex, .x = (Uint32)u->x, .y = (Uint32)u->y,
                                    .w = (Uint32)u->w, .h = (Uint32)u->h, .d = 1};
        SDL_UploadToGPUTexture(cp, &src, &dst, false);
        off += (uint32_t)(u->w * u->h * 4);
        free(u->pixels);
    }
    SDL_EndGPUCopyPass(cp);
    toff = off;
    nuploads = 0;
    for (uint32_t i = 0; i < ndraws;) {
        GpuTex *target = draws[i].target, *glow = draws[i].how == DRAW_SPRITE ? draws[i].glow : NULL, *both[2] = {target, glow};
        SDL_GPUColorTargetInfo ct[2];
        for (int k = 0; k < (glow ? 2 : 1); k++) {
            ct[k] = (SDL_GPUColorTargetInfo){.texture = both[k]->tex, .store_op = SDL_GPU_STOREOP_STORE,
                                             .load_op = both[k]->cleared ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR,
                                             .clear_color = {0, 0, 0, both[k]->bare ? 0 : 1}};
            both[k]->cleared = true;
        }
        SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cmd, ct, glow ? 2 : 1, NULL);
        SDL_GPUViewport vp = {0, 0, (float)target->w, (float)target->h, 0, 1};
        SDL_SetGPUViewport(rp, &vp);
        float size[4] = {(float)target->w, (float)target->h, 0, 0};
        SDL_PushGPUVertexUniformData(cmd, 0, size, sizeof size);
        SDL_BindGPUVertexBuffers(rp, 0, &(SDL_GPUBufferBinding){vbuf, voff}, 1);
        SDL_GPUGraphicsPipeline *bound = NULL;
        for (; i < ndraws && draws[i].target == target && (draws[i].how == DRAW_SPRITE) == (glow != NULL); i++) {
            Draw *d = &draws[i];
            SDL_GPUGraphicsPipeline *p = d->how == DRAW_SPRITE  ? sprite_pipe[d->pass][d->st.blend]
                                         : d->how == DRAW_PASS  ? pass_pipe[d->pass]
                                         : d->how == DRAW_MASK  ? mask_pipe
                                         : d->how == DRAW_LIGHT ? light_pipe
                                         : d->how == DRAW_SHADE ? shade_pipe
                                         : d->st.blend          ? pipe_blend
                                                                : pipe_opaque;
            if (p != bound)
                SDL_BindGPUGraphicsPipeline(rp, bound = p);
            SDL_Rect sc = {d->st.scissor[0], d->st.scissor[1], d->st.scissor[2], d->st.scissor[3]};
            SDL_Rect all = {0, 0, target->w, target->h}, cut;
            if (!SDL_GetRectIntersection(&sc, &all, &cut))
                continue;
            SDL_SetGPUScissor(rp, &cut);
            SDL_GPUTextureSamplerBinding tsb[6] = {{d->tex->tex, samplers[d->st.linear][d->st.wrap]}};
            Uint32 ntex = d->how == DRAW_TL || d->how == DRAW_SHADE ? 1 : d->how == DRAW_SPRITE ? 6 : d->how == DRAW_PASS ? 5 : 0;
            for (Uint32 k = 1; k < ntex; k++)
                tsb[k] = (SDL_GPUTextureSamplerBinding){d->more[k - 1]->tex, samplers[1][0]};
            if (d->how == DRAW_PASS)
                tsb[0].sampler = samplers[1][0];
            if (ntex)
                SDL_BindGPUFragmentSamplers(rp, 0, tsb, ntex);
            if (d->how == DRAW_TL) {
                float mode[4] = {d->st.flat ? 1.0f : 0.0f, d->st.specular ? 1.0f : 0.0f,
                                 d->st.pixels ? 2.0f : d->st.linear && patch_on(P_FINE_FILTER) ? 1.0f : 0.0f,
                                 d->st.blend && patch_on(P_SMOOTH_FIGURES) ? 1.0f : 0.0f};
                SDL_PushGPUFragmentUniformData(cmd, 0, mode, sizeof mode);
            } else if (d->how == DRAW_PASS) {
                SDL_PushGPUFragmentUniformData(cmd, 0, extras + d->extra, 12 * sizeof *extras);
            } else if (d->how == DRAW_SPRITE) {
                static struct { float own[7][4]; GpuWorld w; uint32_t tiles[SHARP_TILES]; } u;
                memcpy(u.own, extras + d->extra, sizeof u.own);
                u.w = world_now;
                if (d->tiles)
                    memcpy(u.tiles, extras + d->tiles - 1, sizeof u.tiles);
                else
                    memset(u.tiles, 0, sizeof u.tiles);
                SDL_PushGPUFragmentUniformData(cmd, 0, &u, sizeof u);
            } else {
                float which[4] = {(float)d->pass};
                SDL_PushGPUFragmentUniformData(cmd, 0, which, sizeof which);
            }
            if (d->how == DRAW_MASK) {
                SDL_BindGPUIndexBuffer(rp, &(SDL_GPUBufferBinding){net, 0}, SDL_GPU_INDEXELEMENTSIZE_32BIT);
                SDL_DrawGPUIndexedPrimitives(rp, d->count, 1, 0, (Sint32)d->first, 0);
            } else {
                SDL_DrawGPUPrimitives(rp, d->count, 1, d->first, 0);
            }
        }
        SDL_EndGPURenderPass(rp);
    }
    voff += vbytes;
    ndraws = nverts = nextras = 0;
    batch++;
}

/* everything recorded goes to the card; the next frame starts the
 * buffers from the front */
static void flush_job(void *args)
{
    (void)args;
    gpu_flush();
}

void gpu_flush(void)
{
    if (!draw_here()) {
        draw_later(flush_job, &(int){0}, sizeof(int));
        draw_wait(draw_mark());
        return;
    }
    record();
    /* never more than three frames ahead of the card: SDL keeps every buffer it had to cycle, and
     * without this the game's burst of frames after loading took over 1 GB for good */
    static SDL_GPUFence *ahead[3];
    static int at;
    if (cmd) {
        if (ahead[at]) {
            SDL_WaitForGPUFences(device, true, &ahead[at], 1);
            SDL_ReleaseGPUFence(device, ahead[at]);
        }
        if (!(ahead[at] = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd)))
            fatal("GPU submit: %s", SDL_GetError());
        at = (at + 1) % 3;
    }
    cmd = NULL;
    toff = voff = 0;
}

/* the target's pixels, four bytes each, for screenshots; waits for the card */
typedef struct { GpuTex *t; uint8_t *out; } Download;
static void download_job(void *args) { gpu_download(((Download *)args)->t, ((Download *)args)->out); }

void gpu_download(GpuTex *t, uint8_t *out)
{
    if (!draw_here()) {
        draw_later(download_job, &(Download){t, out}, sizeof(Download));
        draw_wait(draw_mark());
        return;
    }
    gpu_flush();
    uint32_t bytes = (uint32_t)(t->w * t->h * 4);
    SDL_GPUTransferBufferCreateInfo ti = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = bytes};
    SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer(device, &ti);
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!tb || !cmd)
        fatal("GPU download: %s", SDL_GetError());
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion src = {.texture = t->tex, .w = (Uint32)t->w, .h = (Uint32)t->h, .d = 1};
    SDL_GPUTextureTransferInfo dst = {.transfer_buffer = tb, .pixels_per_row = (Uint32)t->w,
                                      .rows_per_layer = (Uint32)t->h};
    SDL_DownloadFromGPUTexture(cp, &src, &dst);
    SDL_EndGPUCopyPass(cp);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!fence)
        fatal("GPU download: %s", SDL_GetError());
    SDL_WaitForGPUFences(device, true, &fence, 1);
    SDL_ReleaseGPUFence(device, fence);
    memcpy(out, SDL_MapGPUTransferBuffer(device, tb, false), bytes);
    SDL_UnmapGPUTransferBuffer(device, tb);
    SDL_ReleaseGPUTransferBuffer(device, tb);
}

void gpu_download_rgb565(GpuTex *t, uint16_t *out)
{
    uint8_t *px = malloc((size_t)t->w * t->h * 4), *p = px;
    if (!px)
        fatal("out of memory for a GPU download");
    gpu_download(t, px);
    for (int i = 0; i < t->w * t->h; i++, p += 4)
        out[i] = (uint16_t)((p[0] >> 3) << 11 | (p[1] >> 2) << 5 | p[2] >> 3);
    free(px);
}
