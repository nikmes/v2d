#include "v2d_shader.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "v2d.h"

extern void TraceLog(int logLevel, const char *text, ...) __attribute__((weak));
extern unsigned char *LoadFileData(const char *fileName, int *dataSize) __attribute__((weak));
extern void UnloadFileData(unsigned char *data) __attribute__((weak));

#define V2D_SHADER_MAX_SOURCE 32768u

/* Backend hooks: platform/vita implementation in v2d_vita_shader.c; host tests
 * can provide their own strong definitions. */
extern int v2d__shader_backend_create(int slot, const char *vs, unsigned int vs_len,
                                      const char *fs, unsigned int fs_len)
    __attribute__((weak));
extern void v2d__shader_backend_destroy(int slot) __attribute__((weak));
extern int v2d__shader_backend_uniform_info(int slot, const char *name,
                                            V2dShaderUniformInfo *info)
    __attribute__((weak));
extern int v2d__shader_backend_bind_uniform(int slot, int loc, const char *name)
    __attribute__((weak));

typedef struct V2dShaderSlot {
    int active;
    unsigned int handle;
    int *locs;
    int loc_count;
    char loc_name[V2D_MAX_SHADER_UNIFORMS][32];
    V2dShaderUniformInfo loc_info[V2D_MAX_SHADER_UNIFORMS];
    int loc_bound[V2D_MAX_SHADER_UNIFORMS];
    float values[V2D_MAX_SHADER_UNIFORMS][V2D_SHADER_MAX_USER_FLOATS];
    uint32_t texture2;
} V2dShaderSlot;

static V2dShaderSlot s_slots[V2D_MAX_SHADERS];
static unsigned int s_next_handle = 1u;
static int s_active_slot = -1;
static int s_warned_invalid_mode;
static int s_warned_bad_texture_loc;
static int s_warned_bad_value;
static int s_warned_shader_limit;
static int s_warned_uniform_limit;

static void flush_if_active(int slot);

static void shader_log(int level, const char *fmt, ...)
{
    if (!TraceLog) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TraceLog(level, "%s", buf);
}

static int slot_from_shader(Shader shader)
{
    if (shader.id == 0u) return -1;
    for (int i = 0; i < V2D_MAX_SHADERS; i++) {
        if (s_slots[i].active && s_slots[i].handle == shader.id) return i;
    }
    return -1;
}

static unsigned int bounded_len(const char *s, int *ok)
{
    *ok = 0;
    if (!s) return 0u;
    for (unsigned int i = 0; i <= V2D_SHADER_MAX_SOURCE; i++) {
        if (s[i] == '\0') {
            *ok = 1;
            return i;
        }
    }
    return 0u;
}

static char *read_text_file(const char *fileName, unsigned int *out_len)
{
    if (!fileName || fileName[0] == '\0') return NULL;
    if (!LoadFileData || !UnloadFileData) return NULL;
    int size = 0;
    unsigned char *data = LoadFileData(fileName, &size);
    if (!data) return NULL;
    if (size <= 0 || (unsigned int)size > V2D_SHADER_MAX_SOURCE) {
        UnloadFileData(data);
        return NULL;
    }
    char *text = (char *)malloc((size_t)size + 1u);
    if (!text) {
        UnloadFileData(data);
        return NULL;
    }
    memcpy(text, data, (size_t)size);
    text[size] = '\0';
    UnloadFileData(data);
    *out_len = (unsigned int)size;
    return text;
}

static Shader make_invalid(void)
{
    Shader s;
    memset(&s, 0, sizeof(s));
    return s;
}

static Shader load_common(const char *vs, unsigned int vs_len, int have_vs, const char *fs,
                          unsigned int fs_len, const char *tag)
{
    Shader invalid = make_invalid();
    if (!fs || fs_len == 0u || fs_len > V2D_SHADER_MAX_SOURCE) {
        shader_log(LOG_WARNING, "SHADER: %s: missing or oversized fragment source", tag);
        return invalid;
    }
    if (have_vs && (!vs || vs_len == 0u || vs_len > V2D_SHADER_MAX_SOURCE)) {
        shader_log(LOG_WARNING, "SHADER: %s: oversized vertex source", tag);
        return invalid;
    }
    if (!v2d__shader_backend_create || !v2d__shader_backend_destroy) {
        shader_log(LOG_WARNING, "SHADER: %s: no shader backend available", tag);
        return invalid;
    }
    int slot = -1;
    for (int i = 0; i < V2D_MAX_SHADERS; i++) {
        if (!s_slots[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        if (!s_warned_shader_limit) {
            s_warned_shader_limit = 1;
            shader_log(LOG_WARNING, "SHADER: live shader limit (%d) reached", V2D_MAX_SHADERS);
        }
        return invalid;
    }
    memset(&s_slots[slot], 0, sizeof(s_slots[slot]));
    if (v2d__shader_backend_create(slot, have_vs ? vs : NULL, have_vs ? vs_len : 0u, fs,
                                   fs_len) < 0) {
        shader_log(LOG_WARNING, "SHADER: %s: compile/register failed", tag);
        return invalid;
    }
    int *locs = (int *)malloc((size_t)RL_MAX_SHADER_LOCATIONS * sizeof(int));
    if (!locs) {
        v2d__shader_backend_destroy(slot);
        return invalid;
    }
    for (int i = 0; i < RL_MAX_SHADER_LOCATIONS; i++) locs[i] = -1;
    s_slots[slot].active = 1;
    s_slots[slot].handle = s_next_handle++;
    if (s_slots[slot].handle == 0u) s_slots[slot].handle = s_next_handle++;
    s_slots[slot].locs = locs;
    s_slots[slot].loc_count = 0;
    s_slots[slot].texture2 = 0u;
    Shader out;
    out.id = s_slots[slot].handle;
    out.locs = locs;
    return out;
}

Shader LoadShaderFromMemory(const char *vsCode, const char *fsCode)
{
    int ok_fs = 0;
    unsigned int fs_len = bounded_len(fsCode, &ok_fs);
    if (!ok_fs) return make_invalid();
    int have_vs = 0;
    unsigned int vs_len = 0u;
    if (vsCode && vsCode[0] != '\0') {
        int ok_vs = 0;
        vs_len = bounded_len(vsCode, &ok_vs);
        if (!ok_vs) return make_invalid();
        have_vs = 1;
    }
    return load_common(vsCode, vs_len, have_vs, fsCode, fs_len, "memory");
}

Shader LoadShader(const char *vsFileName, const char *fsFileName)
{
    Shader invalid = make_invalid();
    if (!fsFileName || fsFileName[0] == '\0') {
        shader_log(LOG_WARNING, "SHADER: LoadShader: missing fragment file");
        return invalid;
    }
    unsigned int fs_len = 0u;
    char *fs = read_text_file(fsFileName, &fs_len);
    if (!fs) {
        shader_log(LOG_WARNING, "SHADER: LoadShader: cannot read '%s'", fsFileName);
        return invalid;
    }
    int have_vs = (vsFileName && vsFileName[0] != '\0');
    unsigned int vs_len = 0u;
    char *vs = NULL;
    if (have_vs) {
        vs = read_text_file(vsFileName, &vs_len);
        if (!vs) {
            free(fs);
            shader_log(LOG_WARNING, "SHADER: LoadShader: cannot read '%s'", vsFileName);
            return invalid;
        }
    }
    Shader out = load_common(vs, vs_len, have_vs, fs, fs_len, "file");
    free(fs);
    free(vs);
    return out;
}

bool IsShaderValid(Shader shader)
{
    return slot_from_shader(shader) >= 0;
}

void UnloadShader(Shader shader)
{
    int slot = slot_from_shader(shader);
    if (slot < 0) return;
    v2d_flush();
    if (s_active_slot == slot) s_active_slot = -1;
    if (v2d__shader_backend_destroy) v2d__shader_backend_destroy(slot);
    int *locs = s_slots[slot].locs;
    memset(&s_slots[slot], 0, sizeof(s_slots[slot]));
    free(locs);
}

void BeginShaderMode(Shader shader)
{
    int slot = slot_from_shader(shader);
    if (slot < 0) {
        if (!s_warned_invalid_mode) {
            s_warned_invalid_mode = 1;
            shader_log(LOG_WARNING, "SHADER: BeginShaderMode with invalid shader, using default");
        }
        s_active_slot = -1;
        return;
    }
    s_active_slot = slot;
}

void EndShaderMode(void)
{
    s_active_slot = -1;
}

void v2d__shader_reset_active(void)
{
    s_active_slot = -1;
}

void v2d__shader_slot_unloaded(int slot)
{
    if (s_active_slot == slot) s_active_slot = -1;
}

int v2d__shader_active_slot(void)
{
    if (s_active_slot < 0 || s_active_slot >= V2D_MAX_SHADERS) return -1;
    if (!s_slots[s_active_slot].active) return -1;
    return s_active_slot;
}

uint32_t v2d__shader_secondary_texture(int slot)
{
    if (slot < 0 || slot >= V2D_MAX_SHADERS || !s_slots[slot].active) return 0u;
    return s_slots[slot].texture2;
}

int GetShaderLocation(Shader shader, const char *uniformName)
{
    int slot = slot_from_shader(shader);
    if (slot < 0 || !uniformName || uniformName[0] == '\0') return -1;
    V2dShaderSlot *s = &s_slots[slot];
    for (int i = 0; i < s->loc_count; i++) {
        if (strcmp(s->loc_name[i], uniformName) == 0) return i;
    }
    if (s->loc_count >= V2D_MAX_SHADER_UNIFORMS) {
        if (!s_warned_uniform_limit) {
            s_warned_uniform_limit = 1;
            shader_log(LOG_WARNING, "SHADER: uniform location limit (%d) reached",
                       V2D_MAX_SHADER_UNIFORMS);
        }
        return -1;
    }
    if (!v2d__shader_backend_uniform_info || !v2d__shader_backend_bind_uniform) return -1;
    V2dShaderUniformInfo info;
    memset(&info, 0, sizeof(info));
    if (v2d__shader_backend_uniform_info(slot, uniformName, &info) < 0) return -1;
    if (info.components < 1 || info.components > 4 || info.array_size < 1 ||
        info.components * info.array_size > V2D_SHADER_MAX_USER_FLOATS) {
        shader_log(LOG_WARNING, "SHADER: uniform '%s' has unsupported size %dx%d", uniformName,
                   info.components, info.array_size);
        return -1;
    }
    if (info.is_sampler && info.sampler_unit > 1) {
        shader_log(LOG_WARNING, "SHADER: sampler '%s' uses unsupported unit %d", uniformName,
                   info.sampler_unit);
        return -1;
    }
    if (strlen(uniformName) >= sizeof(s->loc_name[0])) return -1;
    flush_if_active(slot);
    int loc = s->loc_count;
    if (v2d__shader_backend_bind_uniform(slot, loc, uniformName) < 0) return -1;
    memcpy(s->loc_name[loc], uniformName, strlen(uniformName) + 1u);
    s->loc_info[loc] = info;
    s->loc_bound[loc] = 1;
    memset(s->values[loc], 0, sizeof(s->values[loc]));
    s->loc_count++;
    if (shader.locs && loc < RL_MAX_SHADER_LOCATIONS) shader.locs[loc] = loc;
    return loc;
}

int GetShaderLocationAttrib(Shader shader, const char *attribName)
{
    if (slot_from_shader(shader) < 0 || !attribName) return -1;
    if (strcmp(attribName, "aPos") == 0) return SHADER_LOC_VERTEX_POSITION;
    if (strcmp(attribName, "aUV") == 0) return SHADER_LOC_VERTEX_TEXCOORD01;
    if (strcmp(attribName, "aColor") == 0) return SHADER_LOC_VERTEX_COLOR;
    return -1;
}

static int uniform_type_components(int uniformType)
{
    switch (uniformType) {
    case SHADER_UNIFORM_FLOAT:
    case SHADER_UNIFORM_INT:
    case SHADER_UNIFORM_UINT:
        return 1;
    case SHADER_UNIFORM_VEC2:
    case SHADER_UNIFORM_IVEC2:
    case SHADER_UNIFORM_UIVEC2:
        return 2;
    case SHADER_UNIFORM_VEC3:
    case SHADER_UNIFORM_IVEC3:
    case SHADER_UNIFORM_UIVEC3:
        return 3;
    case SHADER_UNIFORM_VEC4:
    case SHADER_UNIFORM_IVEC4:
    case SHADER_UNIFORM_UIVEC4:
        return 4;
    case SHADER_UNIFORM_SAMPLER2D:
        return 0;
    default:
        return -1;
    }
}

static int value_is_float_type(int uniformType)
{
    return uniformType >= SHADER_UNIFORM_FLOAT && uniformType <= SHADER_UNIFORM_VEC4;
}

static void flush_if_active(int slot)
{
    if (v2d__shader_active_slot() == slot) v2d_flush();
}

void SetShaderValueV(Shader shader, int locIndex, const void *value, int uniformType, int count)
{
    int slot = slot_from_shader(shader);
    if (slot < 0 || !value || locIndex < 0 || count < 1) return;
    V2dShaderSlot *s = &s_slots[slot];
    if (locIndex >= s->loc_count || !s->loc_bound[locIndex]) return;
    const V2dShaderUniformInfo *info = &s->loc_info[locIndex];
    int comps = uniform_type_components(uniformType);
    if (comps < 0 || info->is_sampler || comps != info->components ||
        count > info->array_size || count * comps > V2D_SHADER_MAX_USER_FLOATS) {
        if (!s_warned_bad_value) {
            s_warned_bad_value = 1;
            shader_log(LOG_WARNING, "SHADER: SetShaderValue type/count mismatch at loc %d",
                       locIndex);
        }
        return;
    }
    flush_if_active(slot);
    memset(s->values[locIndex], 0, sizeof(s->values[locIndex]));
    int nvals = count * comps;
    if (value_is_float_type(uniformType)) {
        memcpy(s->values[locIndex], value, (size_t)nvals * sizeof(float));
    } else {
        int is_unsigned = (uniformType >= SHADER_UNIFORM_UINT &&
                           uniformType <= SHADER_UNIFORM_UIVEC4);
        for (int i = 0; i < nvals; i++) {
            if (is_unsigned) {
                uint32_t raw = 0;
                memcpy(&raw, (const unsigned char *)value + (size_t)i * 4u, 4u);
                s->values[locIndex][i] = (float)raw;
            } else {
                int32_t raw = 0;
                memcpy(&raw, (const unsigned char *)value + (size_t)i * 4u, 4u);
                s->values[locIndex][i] = (float)raw;
            }
        }
    }
}

void SetShaderValue(Shader shader, int locIndex, const void *value, int uniformType)
{
    int slot = slot_from_shader(shader);
    if (slot < 0) return;
    if (locIndex < 0 || locIndex >= s_slots[slot].loc_count) return;
    if (uniformType == SHADER_UNIFORM_SAMPLER2D) {
        if (!s_warned_bad_value) {
            s_warned_bad_value = 1;
            shader_log(LOG_WARNING, "SHADER: use SetShaderValueTexture for sampler2d uniforms");
        }
        return;
    }
    SetShaderValueV(shader, locIndex, value, uniformType, 1);
}

void SetShaderValueMatrix(Shader shader, int locIndex, Matrix mat)
{
    int slot = slot_from_shader(shader);
    if (slot < 0) return;
    V2dShaderSlot *s = &s_slots[slot];
    if (locIndex < 0 || locIndex >= s->loc_count || !s->loc_bound[locIndex]) return;
    const V2dShaderUniformInfo *info = &s->loc_info[locIndex];
    if (info->is_sampler || info->components != 4 || info->array_size != 4) {
        if (!s_warned_bad_value) {
            s_warned_bad_value = 1;
            shader_log(LOG_WARNING, "SHADER: SetShaderValueMatrix loc %d is not a float4x4 uniform",
                       locIndex);
        }
        return;
    }
    flush_if_active(slot);
    memset(s->values[locIndex], 0, sizeof(s->values[locIndex]));
    memcpy(s->values[locIndex], &mat, 16u * sizeof(float));
}

void SetShaderValueTexture(Shader shader, int locIndex, Texture2D texture)
{
    int slot = slot_from_shader(shader);
    if (slot < 0) return;
    V2dShaderSlot *s = &s_slots[slot];
    if (locIndex < 0 || locIndex >= s->loc_count || !s->loc_bound[locIndex]) return;
    const V2dShaderUniformInfo *info = &s->loc_info[locIndex];
    if (!info->is_sampler) {
        if (!s_warned_bad_texture_loc) {
            s_warned_bad_texture_loc = 1;
            shader_log(LOG_WARNING, "SHADER: SetShaderValueTexture loc %d is not a sampler2d",
                       locIndex);
        }
        return;
    }
    if (info->sampler_unit == 0) {
        if (!s_warned_bad_texture_loc) {
            s_warned_bad_texture_loc = 1;
            shader_log(LOG_WARNING,
                       "SHADER: primary sampler is bound to the draw texture; use a second sampler");
        }
        return;
    }
    flush_if_active(slot);
    s->texture2 = texture.id;
}

static int loc_packed_floats(const V2dShaderUniformInfo *info)
{
    if (info->is_sampler) return 0;
    int total = info->components * info->array_size;
    if (total < 1) total = 1;
    return (total + 3) & ~3;
}

int v2d__shader_uniform_pack_size(int slot)
{
    if (slot < 0 || slot >= V2D_MAX_SHADERS || !s_slots[slot].active) return 0;
    const V2dShaderSlot *s = &s_slots[slot];
    int total = 0;
    for (int i = 0; i < s->loc_count; i++) {
        if (s->loc_bound[i]) total += loc_packed_floats(&s->loc_info[i]);
    }
    return total;
}

int v2d__shader_pack_uniforms(int slot, float *dst, int max_floats)
{
    if (!dst || slot < 0 || slot >= V2D_MAX_SHADERS || !s_slots[slot].active) return -1;
    const V2dShaderSlot *s = &s_slots[slot];
    int off = 0;
    for (int i = 0; i < s->loc_count; i++) {
        if (!s->loc_bound[i]) continue;
        const V2dShaderUniformInfo *info = &s->loc_info[i];
        if (info->is_sampler) continue;
        int count = info->components * info->array_size;
        int align4 = loc_packed_floats(info);
        if (off + align4 > max_floats) return -1;
        memcpy(dst + off, s->values[i], (size_t)count * sizeof(float));
        for (int j = count; j < align4; j++) dst[off + j] = 0.0f;
        off += align4;
    }
    return off;
}
