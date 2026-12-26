/*
 * v2d shader provider: compile the fixed Cg sources with SceShaccCg
 * (libshacccg.suprx supplied by the user), cache the resulting GXP blobs under
 * ux0:data/VITD00001/shaders, and hand the blobs to the program layer.
 */
#include "v2d_vita_internal.h"
#include "v2d_builtin_shaders.h"
#include "v2d_gfx.h"
#include "v2d_shader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/shacccg.h>

#define V2D_SHADER_CACHE_TAG 0x76326431u /* "v2d1" */
#define V2D_USER_SHADER_CACHE_TAG 0x76326455u /* "v2dU" */
#define V2D_SHADER_MAX_SOURCE 32768u
#define V2D_GXP_MAX_SIZE (64u * 1024u)
#define V2D_SHADER_COUNT 9u

typedef struct V2dShaderDesc {
    const char *name;
    const char *file_name;
    const unsigned char *src;
    unsigned int size;
    SceGxmProgramType type;
} V2dShaderDesc;

static const V2dShaderDesc k_shaders[V2D_SHADER_COUNT] = {
    { "clear_v", "clear_v.cg", v2d_cg_clear_v, v2d_cg_clear_v_size, SCE_GXM_VERTEX_PROGRAM },
    { "clear_f", "clear_f.cg", v2d_cg_clear_f, v2d_cg_clear_f_size, SCE_GXM_FRAGMENT_PROGRAM },
    { "quad_v", "quad_v.cg", v2d_cg_quad_v, v2d_cg_quad_v_size, SCE_GXM_VERTEX_PROGRAM },
    { "solid_f", "solid_f.cg", v2d_cg_solid_f, v2d_cg_solid_f_size, SCE_GXM_FRAGMENT_PROGRAM },
    { "rgba_f", "rgba_f.cg", v2d_cg_rgba_f, v2d_cg_rgba_f_size, SCE_GXM_FRAGMENT_PROGRAM },
    { "mask_f", "mask_f.cg", v2d_cg_mask_f, v2d_cg_mask_f_size, SCE_GXM_FRAGMENT_PROGRAM },
    { "effect_f", "effect_f.cg", v2d_cg_effect_f, v2d_cg_effect_f_size, SCE_GXM_FRAGMENT_PROGRAM },
    { "transition_f", "transition_f.cg", v2d_cg_transition_f, v2d_cg_transition_f_size, SCE_GXM_FRAGMENT_PROGRAM },
    { "grade_f", "grade_f.cg", v2d_cg_grade_f, v2d_cg_grade_f_size, SCE_GXM_FRAGMENT_PROGRAM },
};

static SceUID s_shacccg_mod = -1;
static unsigned char *s_blobs[V2D_SHADER_COUNT];
static unsigned int s_blob_sizes[V2D_SHADER_COUNT];
static int s_loaded;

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

static void shader_cache_path(const V2dShaderDesc *d, int user, char *out, size_t out_size)
{
    unsigned int h = fnv1a(d->src, d->size, 2166136261u);
    if (!user) {
        h = fnv1a(&(const unsigned int){ V2D_SHADER_CACHE_TAG }, sizeof(unsigned int), h);
        snprintf(out, out_size, "%s/%s_%08X.gxp", V2D_SHADER_DIR, d->name, h);
    } else {
        h = fnv1a(&(const unsigned int){ V2D_USER_SHADER_CACHE_TAG }, sizeof(unsigned int), h);
        unsigned int t = (unsigned int)d->type;
        h = fnv1a(&t, sizeof(unsigned int), h);
        snprintf(out, out_size, "%s/user_%c_%08X.gxp", V2D_SHADER_DIR,
                 d->type == SCE_GXM_VERTEX_PROGRAM ? 'v' : 'f', h);
    }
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

static void *cg_malloc(unsigned int size);
static void cg_free(void *ptr);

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

static void *cg_malloc(unsigned int size)
{
    return malloc((size_t)size);
}

static void cg_free(void *ptr)
{
    free(ptr);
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

static unsigned char *load_cached(const V2dShaderDesc *d, int user, unsigned int *out_size)
{
    char path[256];
    shader_cache_path(d, user, path, sizeof(path));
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

static unsigned char *compile_shader(const V2dShaderDesc *d, int user, unsigned int *out_size)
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
    shader_cache_path(d, user, path, sizeof(path));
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
    unsigned char *blob = load_cached(d, 0, out_size);
    if (blob) return blob;

    blob = compile_shader(d, 0, out_size);
    if (!blob) return NULL;
    if (validate_gxp(d, blob, *out_size) < 0) {
        free_aligned(blob);
        return NULL;
    }
    return blob;
}

int v2d__shaders_init(void)
{
    if (s_loaded) return 0;

    for (unsigned int i = 0; i < V2D_SHADER_COUNT; i++) {
        s_blobs[i] = get_shader(&k_shaders[i], &s_blob_sizes[i]);
        if (!s_blobs[i]) {
            v2d__log("shaders: failed to obtain %s", k_shaders[i].name);
            v2d__shaders_shutdown();
            return -1;
        }
    }
    s_loaded = 1;
    v2d__log("shaders: ready (%u blobs)", V2D_SHADER_COUNT);
    return 0;
}

void v2d__shaders_shutdown(void)
{
    for (unsigned int i = 0; i < V2D_SHADER_COUNT; i++) {
        free_aligned(s_blobs[i]);
        s_blobs[i] = NULL;
        s_blob_sizes[i] = 0;
    }
    s_loaded = 0;
}

const unsigned char *v2d__shader_blob(const char *name, unsigned int *size)
{
    if (!name) return NULL;
    for (unsigned int i = 0; i < V2D_SHADER_COUNT; i++) {
        if (strcmp(k_shaders[i].name, name) == 0 && s_blobs[i]) {
            if (size) *size = s_blob_sizes[i];
            return s_blobs[i];
        }
    }
    return NULL;
}


/* ---- S25 user shader backend --------------------------------------------- */

static unsigned char *get_user_stage(const char *name, const unsigned char *src, unsigned int size,
                                     SceGxmProgramType type, unsigned int *out_size)
{
    if (!src || size == 0u || size > V2D_SHADER_MAX_SOURCE) return NULL;
    V2dShaderDesc d;
    memset(&d, 0, sizeof(d));
    d.name = name;
    d.file_name = (type == SCE_GXM_VERTEX_PROGRAM) ? "user_v.cg" : "user_f.cg";
    d.src = src;
    d.size = size;
    d.type = type;
    unsigned char *blob = load_cached(&d, 1, out_size);
    if (blob) return blob;
    blob = compile_shader(&d, 1, out_size);
    if (!blob) return NULL;
    if (validate_gxp(&d, blob, *out_size) < 0) {
        free_aligned(blob);
        return NULL;
    }
    return blob;
}

int v2d__shader_backend_create(int slot, const char *vs, unsigned int vs_len, const char *fs,
                               unsigned int fs_len)
{
    if (slot < 0 || slot >= V2D_MAX_SHADERS || !fs || fs_len == 0u) return -1;
    if (!v2d__gxm_is_initialized()) {
        v2d__log("user shader slot %d: GXM/window not initialized", slot);
        return -1;
    }
    char fname[32];
    char vname[32];
    snprintf(fname, sizeof(fname), "user%d_fs", slot);
    snprintf(vname, sizeof(vname), "user%d_vs", slot);
    unsigned int fsize = 0u;
    unsigned char *fblob = get_user_stage(fname, (const unsigned char *)fs, fs_len,
                                          SCE_GXM_FRAGMENT_PROGRAM, &fsize);
    if (!fblob) {
        v2d__log("user shader %s: failed to compile/load", fname);
        return -1;
    }
    int have_vs = (vs && vs_len > 0u);
    unsigned int vsize = 0u;
    unsigned char *vblob = NULL;
    if (have_vs) {
        vblob = get_user_stage(vname, (const unsigned char *)vs, vs_len,
                               SCE_GXM_VERTEX_PROGRAM, &vsize);
        if (!vblob) {
            v2d__log("user shader %s: failed to compile/load", vname);
            free_aligned(fblob);
            return -1;
        }
    }
    int r = v2d__gfx_custom_create((uint32_t)slot, vblob, vsize, fblob, fsize);
    free_aligned(fblob);
    free_aligned(vblob);
    if (r < 0) {
        v2d__log("user shader slot %d: program registration failed", slot);
        return -1;
    }
    if (have_vs) {
        v2d__log("user shader slot %d: ready (fs %u B + vs %u B)", slot, fsize, vsize);
    } else {
        v2d__log("user shader slot %d: ready (fs %u B, default quad_v)", slot, fsize);
    }
    return 0;
}

void v2d__shader_backend_destroy(int slot)
{
    if (slot < 0 || slot >= V2D_MAX_SHADERS) return;
    v2d__gfx_custom_destroy((uint32_t)slot, v2d__gxm_prog_tag());
}

int v2d__shader_backend_uniform_info(int slot, const char *name, V2dShaderUniformInfo *info)
{
    if (!info) return -1;
    int comps = 0, arr = 1, samp = 0, unit = 0, stage = 0;
    if (v2d__gfx_custom_uniform_info((uint32_t)slot, name, &comps, &arr, &samp, &unit,
                                     &stage) < 0) {
        return -1;
    }
    info->components = comps;
    info->array_size = arr;
    info->is_sampler = samp;
    info->sampler_unit = unit;
    info->stage_mask = stage;
    return 0;
}

int v2d__shader_backend_bind_uniform(int slot, int loc, const char *name)
{
    if (loc < 0) return -1;
    return v2d__gfx_custom_bind_uniform((uint32_t)slot, (uint32_t)loc, name);
}
