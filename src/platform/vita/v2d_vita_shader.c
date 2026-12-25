/*
 * v2d Sprint 00 shader path: compile the fixed Cg sources with SceShaccCg
 * (libshacccg.suprx supplied by the user), cache the resulting GXP blobs under
 * ux0:data/VITD00001/shaders, and create the clear vertex/fragment programs.
 */
#include "v2d_vita_internal.h"
#include "v2d_builtin_shaders.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/shacccg.h>

#define V2D_SHADER_CACHE_TAG 0x76326431u /* "v2d1" */
#define V2D_GXP_MAX_SIZE (64u * 1024u)

typedef struct V2dShaderDesc {
    const char *name;
    const char *file_name;
    const unsigned char *src;
    unsigned int size;
    SceGxmProgramType type;
} V2dShaderDesc;

static const V2dShaderDesc k_shaders[] = {
    { "clear_v", "clear_v.cg", v2d_cg_clear_v, v2d_cg_clear_v_size, SCE_GXM_VERTEX_PROGRAM },
    { "clear_f", "clear_f.cg", v2d_cg_clear_f, v2d_cg_clear_f_size, SCE_GXM_FRAGMENT_PROGRAM },
};

static SceUID s_shacccg_mod = -1;

static void *cg_malloc(unsigned int size)
{
    return malloc((size_t)size);
}

static void cg_free(void *ptr)
{
    free(ptr);
}
static unsigned char *s_blob[2];
static unsigned int s_blob_size[2];
static SceGxmShaderPatcherId s_id[2];
static SceGxmVertexProgram *s_clear_vp;
static SceGxmFragmentProgram *s_clear_fp;
static const SceGxmProgramParameter *s_clear_color_param;
static SceUID s_geom_uid = -1;
static void *s_clear_verts;
static void *s_clear_indices;

static void *alloc_aligned(size_t size, size_t align)
{
    void *raw = malloc(size + align + sizeof(void *));
    if (!raw) return NULL;
    uintptr_t p = ((uintptr_t)raw + sizeof(void *) + align - 1) & ~(uintptr_t)(align - 1);
    ((void **)p)[-1] = raw;
    return (void *)p;
}

static void free_aligned(void *ptr)
{
    if (ptr) free(((void **)ptr)[-1]);
}

static unsigned int fnv1a(const void *data, unsigned int size, unsigned int seed)
{
    const unsigned char *p = (const unsigned char *)data;
    unsigned int h = seed;
    for (unsigned int i = 0; i < size; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static void shader_cache_path(const V2dShaderDesc *d, char *out, size_t out_size)
{
    unsigned int h = fnv1a(d->src, d->size, 2166136261u);
    h = fnv1a(&(const unsigned int){ V2D_SHADER_CACHE_TAG }, sizeof(unsigned int), h);
    snprintf(out, out_size, "%s/%s_%08X.gxp", V2D_SHADER_DIR, d->name, h);
}

static unsigned char *read_file(const char *path, unsigned int *out_size)
{
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(path, &st) < 0) return NULL;
    if (st.st_size <= 0 || st.st_size > (SceOff)V2D_GXP_MAX_SIZE) return NULL;

    unsigned int size = (unsigned int)st.st_size;
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return NULL;

    unsigned char *buf = (unsigned char *)alloc_aligned(size, 16);
    if (!buf) {
        sceIoClose(fd);
        return NULL;
    }

    int total = 0;
    while (total < (int)size) {
        int n = sceIoRead(fd, buf + total, (unsigned int)((int)size - total));
        if (n <= 0) break;
        total += n;
    }
    sceIoClose(fd);
    if (total != (int)size) {
        free_aligned(buf);
        return NULL;
    }
    *out_size = size;
    return buf;
}

static int write_file(const char *path, const void *data, unsigned int size)
{
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd < 0) return -1;
    int total = 0;
    while (total < (int)size) {
        int n = sceIoWrite(fd, (const unsigned char *)data + total, size - (unsigned int)total);
        if (n <= 0) break;
        total += n;
    }
    sceIoClose(fd);
    return total == (int)size ? 0 : -1;
}

static int load_shacccg(void)
{
    if (s_shacccg_mod >= 0) return 0;

    static const char *paths[] = {
        "ur0:data/external/libshacccg.suprx",
        "ur0:data/libshacccg.suprx",
    };
    for (unsigned int i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        SceUID mod = sceKernelLoadStartModule(paths[i], 0, NULL, 0, NULL, NULL);
        if (mod >= 0) {
            s_shacccg_mod = mod;
            int alloc_ret = sceShaccCgSetDefaultAllocator(cg_malloc, cg_free);
            v2d__log("shacccg: SetDefaultAllocator ret=0x%08X", (unsigned int)alloc_ret);
            const char *ver = sceShaccCgGetVersionString();
            v2d__log("shacccg: loaded %s (module 0x%08X, version %s)", paths[i], (unsigned int)mod,
                     ver ? ver : "?");
            return 0;
        }
        v2d__log("shacccg: load %s failed 0x%08X", paths[i], (unsigned int)mod);
    }
    return -1;
}

static SceShaccCgSourceFile s_cg_source;

static SceShaccCgSourceFile *cg_open_file(const char *file_name,
                                          const SceShaccCgSourceLocation *included_from,
                                          const SceShaccCgCompileOptions *options,
                                          const char **error_string)
{
    (void)included_from;
    (void)options;
    if (file_name && strcmp(file_name, s_cg_source.fileName) != 0) {
        if (error_string) *error_string = "unexpected include";
        return NULL;
    }
    return &s_cg_source;
}

static void cg_release_file(const SceShaccCgSourceFile *file, const SceShaccCgCompileOptions *options)
{
    (void)file;
    (void)options;
}

static int validate_gxp(const V2dShaderDesc *d, const unsigned char *blob, unsigned int size)
{
    const SceGxmProgram *program = (const SceGxmProgram *)blob;
    if (size < 16u) return -1;
    int e = sceGxmProgramCheck(program);
    if (e < 0) {
        v2d__log("shader %s: sceGxmProgramCheck failed 0x%08X", d->name, (unsigned int)e);
        return -1;
    }
    if (sceGxmProgramGetType(program) != d->type) {
        v2d__log("shader %s: GXP type mismatch", d->name);
        return -1;
    }
    if (sceGxmProgramGetSize(program) > size) {
        v2d__log("shader %s: GXP size %u exceeds blob %u", d->name, sceGxmProgramGetSize(program), size);
        return -1;
    }
    return 0;
}

static unsigned char *load_cached(const V2dShaderDesc *d, unsigned int *out_size)
{
    char path[256];
    shader_cache_path(d, path, sizeof(path));
    unsigned int size = 0;
    unsigned char *blob = read_file(path, &size);
    if (!blob) return NULL;
    if (validate_gxp(d, blob, size) < 0) {
        v2d__log("shader %s: cached GXP %s invalid, recompiling", d->name, path);
        free_aligned(blob);
        return NULL;
    }
    v2d__log("shader %s: cache hit %s (%u bytes)", d->name, path, size);
    *out_size = size;
    return blob;
}

static unsigned char *compile_shader(const V2dShaderDesc *d, unsigned int *out_size)
{
    if (load_shacccg() < 0) {
        v2d__log("shader %s: no shader compiler available (libshacccg.suprx missing)", d->name);
        return NULL;
    }

    s_cg_source.fileName = d->file_name;
    s_cg_source.text = (const char *)d->src;
    s_cg_source.size = d->size;

    SceShaccCgCompileOptions opts;
    SceShaccCgCallbackList cb;
    memset(&opts, 0, sizeof(opts));
    memset(&cb, 0, sizeof(cb));
    /* The platform returns a non-zero hint here; vitaShaRK/PIB ignore it. */
    int init_ret = sceShaccCgInitializeCompileOptions(&opts);
    v2d__log("shader %s: InitializeCompileOptions ret=0x%08X", d->name, (unsigned int)init_ret);
    sceShaccCgInitializeCallbackList(&cb, SCE_SHACCCG_TRIVIAL);

    opts.mainSourceFile = d->file_name;
    opts.entryFunctionName = "main";
    opts.targetProfile = (d->type == SCE_GXM_VERTEX_PROGRAM) ? SCE_SHACCCG_PROFILE_VP
                                                             : SCE_SHACCCG_PROFILE_FP;
    opts.locale = SCE_SHACCCG_ENGLISH;
    opts.useFx = 0;
    opts.warningLevel = 3;
    opts.optimizationLevel = 3;
    opts.useFastmath = 1;
    opts.useFastint = 1;
    opts.useFastprecision = 0;
    opts.warningsAsErrors = 0;
    opts.performanceWarnings = 0;
    opts.pedantic = 0;
    opts.macroDefinitions = NULL;
    cb.openFile = cg_open_file;
    cb.releaseFile = cg_release_file;

    const SceShaccCgCompileOutput *out = sceShaccCgCompileProgram(&opts, &cb, 0);
    if (!out) {
        v2d__log("shader %s: sceShaccCgCompileProgram returned NULL", d->name);
        return NULL;
    }

    for (int i = 0; i < out->diagnosticCount; i++) {
        const SceShaccCgDiagnosticMessage *m = &out->diagnostics[i];
        unsigned int line = (m->location && m->location->file) ? m->location->lineNumber : 0u;
        v2d__log("shader %s: diagnostic level=%d line=%u: %s", d->name, (int)m->level, line,
                 m->message ? m->message : "(null)");
    }

    unsigned char *blob = NULL;
    unsigned int size = 0;
    if (out->programData && out->programSize > 0) {
        blob = (unsigned char *)alloc_aligned(out->programSize, 16);
        if (blob) {
            memcpy(blob, out->programData, out->programSize);
            size = out->programSize;
        }
    }
    sceShaccCgDestroyCompileOutput(out);

    if (!blob) {
        v2d__log("shader %s: compilation produced no program data", d->name);
        return NULL;
    }
    if (validate_gxp(d, blob, size) < 0) {
        free_aligned(blob);
        return NULL;
    }

    v2d__log("shader %s: compiled %u bytes", d->name, size);
    char path[256];
    shader_cache_path(d, path, sizeof(path));
    if (write_file(path, blob, size) < 0) {
        v2d__log("shader %s: GXP cache write failed (%s)", d->name, path);
    } else {
        v2d__log("shader %s: cached %s", d->name, path);
    }
    *out_size = size;
    return blob;
}

static unsigned char *get_shader(const V2dShaderDesc *d, unsigned int *out_size)
{
    unsigned char *blob = load_cached(d, out_size);
    if (blob) return blob;

    blob = compile_shader(d, out_size);
    if (!blob) return NULL;
    if (validate_gxp(d, blob, *out_size) < 0) {
        free_aligned(blob);
        return NULL;
    }
    return blob;
}

int v2d__shaders_init(void)
{
    SceGxmShaderPatcher *patcher = v2d__gxm_patcher();
    if (!patcher) return -1;

    for (int i = 0; i < 2; i++) {
        s_blob[i] = get_shader(&k_shaders[i], &s_blob_size[i]);
        if (!s_blob[i]) {
            v2d__log("shaders: failed to obtain %s", k_shaders[i].name);
            goto fail;
        }
        int e = sceGxmShaderPatcherRegisterProgram(patcher, (const SceGxmProgram *)s_blob[i], &s_id[i]);
        if (e < 0) {
            v2d__log("shaders: RegisterProgram %s failed 0x%08X", k_shaders[i].name, (unsigned int)e);
            goto fail;
        }
    }

    const SceGxmProgram *vgxp = (const SceGxmProgram *)s_blob[0];
    const SceGxmProgram *fgxp = (const SceGxmProgram *)s_blob[1];

    const SceGxmProgramParameter *pos_param = sceGxmProgramFindParameterByName(vgxp, "aPosition");
    if (!pos_param) {
        v2d__log("shaders: clear_v has no aPosition attribute");
        goto fail;
    }

    SceGxmVertexAttribute attr;
    memset(&attr, 0, sizeof(attr));
    attr.streamIndex = 0;
    attr.offset = 0;
    attr.format = SCE_GXM_ATTRIBUTE_FORMAT_F32;
    attr.componentCount = 2;
    attr.regIndex = (uint16_t)sceGxmProgramParameterGetResourceIndex(pos_param);

    SceGxmVertexStream stream;
    stream.stride = 8;
    stream.indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;

    int e = sceGxmShaderPatcherCreateVertexProgram(patcher, s_id[0], &attr, 1, &stream, 1, &s_clear_vp);
    if (e < 0) {
        v2d__log("shaders: CreateVertexProgram failed 0x%08X", (unsigned int)e);
        goto fail;
    }

    e = sceGxmShaderPatcherCreateFragmentProgram(patcher, s_id[1],
                                                 SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                 SCE_GXM_MULTISAMPLE_NONE, NULL, vgxp, &s_clear_fp);
    if (e < 0) {
        v2d__log("shaders: CreateFragmentProgram failed 0x%08X", (unsigned int)e);
        goto fail;
    }

    s_clear_color_param = sceGxmProgramFindParameterByName(fgxp, "uClearColor");
    if (!s_clear_color_param) {
        v2d__log("shaders: warning: clear_f has no uClearColor uniform");
    }

    void *geom = v2d__gpu_alloc("v2d_clear_geom", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
                                4096, &s_geom_uid, 1);
    if (!geom) goto fail;
    memset(geom, 0, 4096);

    float *verts = (float *)geom;
    verts[0] = -1.0f; verts[1] = -1.0f;
    verts[2] =  3.0f; verts[3] = -1.0f;
    verts[4] = -1.0f; verts[5] =  3.0f;

    uint16_t *indices = (uint16_t *)((unsigned char *)geom + 64);
    indices[0] = 0; indices[1] = 1; indices[2] = 2;

    s_clear_verts = verts;
    s_clear_indices = indices;

    v2d__log("shaders: ready (clear program)");
    return 0;

fail:
    v2d__shaders_shutdown();
    return -1;
}

void v2d__shaders_shutdown(void)
{
    SceGxmShaderPatcher *patcher = v2d__gxm_patcher();
    v2d__log("shaders_shutdown: begin (patcher=%p vp=%p fp=%p)", (void *)patcher,
             (void *)s_clear_vp, (void *)s_clear_fp);

    if (patcher) {
        if (s_clear_vp) {
            sceGxmShaderPatcherReleaseVertexProgram(patcher, s_clear_vp);
            s_clear_vp = NULL;
        }
        v2d__log("shaders_shutdown: vertex program released");
        if (s_clear_fp) {
            sceGxmShaderPatcherReleaseFragmentProgram(patcher, s_clear_fp);
            s_clear_fp = NULL;
        }
        v2d__log("shaders_shutdown: fragment program released");
        for (int i = 0; i < 2; i++) {
            if (s_id[i]) {
                v2d__log("shaders_shutdown: unregister program %d", i);
                sceGxmShaderPatcherUnregisterProgram(patcher, s_id[i]);
                s_id[i] = NULL;
            }
        }
        v2d__log("shaders_shutdown: programs unregistered");
    }

    v2d__log("shaders_shutdown: freeing geometry uid=%d ptr=%p", (int)s_geom_uid, s_clear_verts);
    v2d__gpu_free(s_geom_uid, s_clear_verts);
    s_geom_uid = -1;
    s_clear_verts = NULL;
    s_clear_indices = NULL;
    s_clear_color_param = NULL;
    v2d__log("shaders_shutdown: geometry freed");

    for (int i = 0; i < 2; i++) {
        free_aligned(s_blob[i]);
        s_blob[i] = NULL;
        s_blob_size[i] = 0;
    }
    v2d__log("shaders_shutdown: blobs freed");
}

int v2d__shaders_draw_clear(float r, float g, float b, float a)
{
    if (!s_clear_vp || !s_clear_fp || !s_clear_verts) return -1;
    SceGxmContext *ctx = v2d__gxm_context();
    if (!ctx) return -1;

    sceGxmSetCullMode(ctx, SCE_GXM_CULL_NONE);
    sceGxmSetTwoSidedEnable(ctx, SCE_GXM_TWO_SIDED_DISABLED);
    sceGxmSetFrontDepthWriteEnable(ctx, SCE_GXM_DEPTH_WRITE_DISABLED);
    sceGxmSetFrontDepthFunc(ctx, SCE_GXM_DEPTH_FUNC_ALWAYS);
    sceGxmSetFrontStencilFunc(ctx, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP,
                              SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP, 0xFF, 0xFF);
    sceGxmSetVertexProgram(ctx, s_clear_vp);
    sceGxmSetFragmentProgram(ctx, s_clear_fp);

    void *ub = NULL;
    if (sceGxmReserveFragmentDefaultUniformBuffer(ctx, &ub) >= 0 && ub && s_clear_color_param) {
        const float color[4] = { r, g, b, a };
        sceGxmSetUniformDataF(ub, s_clear_color_param, 0, 4, color);
    }

    sceGxmSetVertexStream(ctx, 0, s_clear_verts);
    return sceGxmDraw(ctx, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16,
                      s_clear_indices, 3);
}
