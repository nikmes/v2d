#include "psp2/gxm.h"
#include "gxm_mock.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct MockVP {
    uint16_t stride;
    int attr_count;
    struct {
        uint16_t offset;
        uint8_t format;
        uint8_t components;
    } attrs[4];
} MockVP;

typedef struct MockDraw {
    uint32_t index_count;
    const void *index_data;
    const void *stream;
} MockDraw;

typedef struct MockFP {
    void *handle;
    int has_blend;
    SceGxmBlendInfo blend;
} MockFP;

static struct {
    int errors;
    char last_error[160];
    int vp_sets;
    int fp_sets;
    int stream_sets;
    int viewport_calls;
    int uniform_reserves;
    int frag_with_blend;
    int frag_without_blend;
    int draws;
    MockDraw draw[64];
    const void *buffers[16];
    uint32_t buffer_sizes[16];
    int buffer_count;
    const void *cur_vp;
    const void *cur_fp;
    const void *cur_stream;
    unsigned char vbuf[256];
    unsigned char fbuf[256];
    float u_screen[4];
    int u_screen_set;
    float u_clear[4];
    int u_clear_set;
    float u_effect[4];
    int u_effect_set;
    float u_tex_size[4];
    int u_tex_size_set;
    float u_transition[4];
    int u_transition_set;
    float u_grade[4];
    int u_grade_set;
    MockVP vps[8];
    int vp_count;
    int program_count;
    int cull_calls;
    int two_sided_calls;
    int depth_write_calls;
    int depth_func_calls;
    int stencil_ref_calls;
    unsigned int stencil_ref;
    int texture_swizzled;
    int texture_linear;
    int texture_binds;
    int texture2_binds;
    int texture_validate;
    int tex_min_filter;
    int tex_mag_filter;
    int tex_mip_filter;
    int tex_u_addr;
    int tex_v_addr;
    int tex_mip_count;
    const SceGxmTexture *last_texture;
    const SceGxmTexture *last_texture2;
    unsigned last_tex_format;
    MockFP fps[64];
    int fp_count;
    int rt_creates;
    int rt_destroys;
    unsigned rt_width;
    unsigned rt_height;
    unsigned rt_scenes;
    int color_calls;
    unsigned color_width;
    unsigned color_height;
    unsigned color_stride;
    int depth_calls;
    unsigned depth_stride;
    float depth_bg_depth;
    int depth_bg_stencil;
    int scene_begins;
    int scene_ends;
    int scene_open;
    const void *scene_targets[32];
    int scene_has_depth[32];
    const void *last_end_fragment_note;
    int unregister_count;
    int fp_release_count;
    int vp_release_count;
    struct {
        char name[32];
        float data[16];
        unsigned int count;
        unsigned int set;
    } custom_u[8];
    int custom_u_count;
    int stencil_event_count;
    struct {
        SceGxmStencilFunc func;
        SceGxmStencilOp sfail;
        SceGxmStencilOp dfail;
        SceGxmStencilOp dpass;
        unsigned int ref;
    } stencil_events[16];
} m;

static void mock_error(const char *fmt, ...)
{
    m.errors++;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m.last_error, sizeof(m.last_error), fmt, ap);
    va_end(ap);
}

void gxm_mock_reset(void)
{
    memset(&m, 0, sizeof(m));
}

void gxm_mock_register_buffer(const void *ptr, uint32_t size)
{
    if (m.buffer_count >= (int)(sizeof(m.buffers) / sizeof(m.buffers[0]))) {
        mock_error("too many registered buffers");
        return;
    }
    m.buffers[m.buffer_count] = ptr;
    m.buffer_sizes[m.buffer_count] = size;
    m.buffer_count++;
}

static int buffer_contains(const void *ptr)
{
    uintptr_t p = (uintptr_t)ptr;
    for (int i = 0; i < m.buffer_count; i++) {
        uintptr_t base = (uintptr_t)m.buffers[i];
        if (p >= base && p < base + m.buffer_sizes[i]) return 1;
    }
    return 0;
}

int gxm_mock_error_count(void) { return m.errors; }
const char *gxm_mock_last_error(void) { return m.last_error; }
int gxm_mock_draw_count(void) { return m.draws; }
int gxm_mock_vp_set_calls(void) { return m.vp_sets; }
int gxm_mock_fp_set_calls(void) { return m.fp_sets; }
int gxm_mock_stream_set_calls(void) { return m.stream_sets; }
int gxm_mock_viewport_calls(void) { return m.viewport_calls; }
int gxm_mock_uniform_reserve_calls(void) { return m.uniform_reserves; }
int gxm_mock_fragment_programs_with_blend(void) { return m.frag_with_blend; }
int gxm_mock_fragment_programs_without_blend(void) { return m.frag_without_blend; }
int gxm_mock_vp_count(void) { return m.vp_count; }
int gxm_mock_vp_attr_count(int vp) { return (vp >= 0 && vp < m.vp_count) ? m.vps[vp].attr_count : -1; }
int gxm_mock_vp_stride(int vp) { return (vp >= 0 && vp < m.vp_count) ? (int)m.vps[vp].stride : -1; }

int gxm_mock_vp_attr(int vp, int index, uint16_t *offset, uint8_t *format, uint8_t *components)
{
    if (vp < 0 || vp >= m.vp_count) return 0;
    if (index < 0 || index >= m.vps[vp].attr_count) return 0;
    if (offset) *offset = m.vps[vp].attrs[index].offset;
    if (format) *format = m.vps[vp].attrs[index].format;
    if (components) *components = m.vps[vp].attrs[index].components;
    return 1;
}

int gxm_mock_draw_info(int index, uint32_t *index_count, const void **index_data,
                       const void **stream)
{
    if (index < 0 || index >= m.draws || index >= 64) return 0;
    if (index_count) *index_count = m.draw[index].index_count;
    if (index_data) *index_data = m.draw[index].index_data;
    if (stream) *stream = m.draw[index].stream;
    return 1;
}

int gxm_mock_last_screen_uniform(float out[4])
{
    if (!m.u_screen_set) return 0;
    memcpy(out, m.u_screen, sizeof(m.u_screen));
    return 1;
}

int gxm_mock_last_clear_uniform(float out[4])
{
    if (!m.u_clear_set) return 0;
    memcpy(out, m.u_clear, sizeof(m.u_clear));
    return 1;
}

int gxm_mock_last_effect_uniform(float out[4])
{
    if (!m.u_effect_set) return 0;
    memcpy(out, m.u_effect, sizeof(m.u_effect));
    return 1;
}

int gxm_mock_last_tex_size_uniform(float out[4])
{
    if (!m.u_tex_size_set) return 0;
    memcpy(out, m.u_tex_size, sizeof(m.u_tex_size));
    return 1;
}

int gxm_mock_last_transition_uniform(float out[4])
{
    if (!m.u_transition_set) return 0;
    memcpy(out, m.u_transition, sizeof(m.u_transition));
    return 1;
}

int gxm_mock_last_grade_uniform(float out[4])
{
    if (!m.u_grade_set) return 0;
    memcpy(out, m.u_grade, sizeof(m.u_grade));
    return 1;
}

int gxm_mock_custom_uniform(const char *name, float out[16], unsigned int *count)
{
    if (!name) return 0;
    for (int i = 0; i < m.custom_u_count; i++) {
        if (m.custom_u[i].set && strcmp(m.custom_u[i].name, name) == 0) {
            if (out) memcpy(out, m.custom_u[i].data, sizeof(m.custom_u[i].data));
            if (count) *count = m.custom_u[i].count;
            return 1;
        }
    }
    return 0;
}
int gxm_mock_unregister_count(void) { return m.unregister_count; }
int gxm_mock_fp_release_count(void) { return m.fp_release_count; }
int gxm_mock_vp_release_count(void) { return m.vp_release_count; }

/* ---- parameter lookup by name ---- */

static const SceGxmProgramParameter k_aPosition = { "aPosition", 0, 14, SCE_GXM_PARAMETER_CATEGORY_ATTRIBUTE, 2, 1, 0 };
static const SceGxmProgramParameter k_aPos = { "aPos", 0, 14, SCE_GXM_PARAMETER_CATEGORY_ATTRIBUTE, 2, 1, 0 };
static const SceGxmProgramParameter k_aUV = { "aUV", 1, 14, SCE_GXM_PARAMETER_CATEGORY_ATTRIBUTE, 2, 1, 0 };
static const SceGxmProgramParameter k_aColor = { "aColor", 2, 14, SCE_GXM_PARAMETER_CATEGORY_ATTRIBUTE, 4, 1, 0 };
static const SceGxmProgramParameter k_uScreen = { "uScreen", 0, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 4, 1, 0 };
static const SceGxmProgramParameter k_uClearColor = { "uClearColor", 0, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 4, 1, 0 };
static const SceGxmProgramParameter k_uEffect = { "uEffect", 1, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 4, 1, 0 };
static const SceGxmProgramParameter k_uTexSize = { "uTexSize", 2, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 4, 1, 0 };
static const SceGxmProgramParameter k_uTransition = { "uTransition", 3, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 4, 1, 0 };
static const SceGxmProgramParameter k_uGrade = { "uGrade", 4, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 4, 1, 0 };
static const SceGxmProgramParameter k_uTex = { "uTex", 0, 0, SCE_GXM_PARAMETER_CATEGORY_SAMPLER, 4, 1, 0 };
static const SceGxmProgramParameter k_uTex2 = { "uTex2", 1, 0, SCE_GXM_PARAMETER_CATEGORY_SAMPLER, 4, 1, 0 };
static const SceGxmProgramParameter k_texture0 = { "texture0", 0, 0, SCE_GXM_PARAMETER_CATEGORY_SAMPLER, 4, 1, 0 };
static const SceGxmProgramParameter k_texture1 = { "texture1", 1, 0, SCE_GXM_PARAMETER_CATEGORY_SAMPLER, 4, 1, 0 };
static const SceGxmProgramParameter k_uTint = { "uTint", 2, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 4, 1, 0 };
static const SceGxmProgramParameter k_uTime = { "uTime", 6, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 1, 1, 0 };
static const SceGxmProgramParameter k_uWeights = { "uWeights", 0, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 1, 2, 0 };
static const SceGxmProgramParameter k_uMode = { "uMode", 7, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 1, 1, 4 };
static const SceGxmProgramParameter k_uMat = { "uMat", 0, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 4, 4, 0 };
static const SceGxmProgramParameter k_uOffset = { "uOffset", 4, 14, SCE_GXM_PARAMETER_CATEGORY_UNIFORM, 4, 1, 0 };

const SceGxmProgramParameter *sceGxmProgramFindParameterByName(const SceGxmProgram *program,
                                                              const char *name)
{
    if (!name) return NULL;
    unsigned char tag = program ? ((const unsigned char *)program)[0] : 0u;
    int role = 0;
    if (tag == 0x56u) role = 1;       /* 'V': vertex-stage mock program */
    else if (tag == 0x46u) role = 2;  /* 'F': fragment-stage mock program */

    if (role == 1) {
        if (strcmp(name, "aPosition") == 0) return &k_aPosition;
        if (strcmp(name, "aPos") == 0) return &k_aPos;
        if (strcmp(name, "aUV") == 0) return &k_aUV;
        if (strcmp(name, "aColor") == 0) return &k_aColor;
        if (strcmp(name, "uScreen") == 0) return &k_uScreen;
        if (strcmp(name, "uOffset") == 0) return &k_uOffset;
        return NULL;
    }
    if (role == 2) {
        if (strcmp(name, "uClearColor") == 0) return &k_uClearColor;
        if (strcmp(name, "uEffect") == 0) return &k_uEffect;
        if (strcmp(name, "uTexSize") == 0) return &k_uTexSize;
        if (strcmp(name, "uTransition") == 0) return &k_uTransition;
        if (strcmp(name, "uGrade") == 0) return &k_uGrade;
        if (strcmp(name, "uTex") == 0) return &k_uTex;
        if (strcmp(name, "uTex2") == 0) return &k_uTex2;
        if (strcmp(name, "texture0") == 0) return &k_texture0;
        if (strcmp(name, "texture1") == 0) return &k_texture1;
        if (strcmp(name, "uTint") == 0) return &k_uTint;
        if (strcmp(name, "uTime") == 0) return &k_uTime;
        if (strcmp(name, "uWeights") == 0) return &k_uWeights;
        if (strcmp(name, "uMode") == 0) return &k_uMode;
        if (strcmp(name, "uMat") == 0) return &k_uMat;
        return NULL;
    }

    if (strcmp(name, "aPosition") == 0) return &k_aPosition;
    if (strcmp(name, "aPos") == 0) return &k_aPos;
    if (strcmp(name, "aUV") == 0) return &k_aUV;
    if (strcmp(name, "aColor") == 0) return &k_aColor;
    if (strcmp(name, "uScreen") == 0) return &k_uScreen;
    if (strcmp(name, "uClearColor") == 0) return &k_uClearColor;
    if (strcmp(name, "uEffect") == 0) return &k_uEffect;
    if (strcmp(name, "uTexSize") == 0) return &k_uTexSize;
    if (strcmp(name, "uTransition") == 0) return &k_uTransition;
    if (strcmp(name, "uGrade") == 0) return &k_uGrade;
    if (strcmp(name, "uTex") == 0) return &k_uTex;
    if (strcmp(name, "uTex2") == 0) return &k_uTex2;
    if (strcmp(name, "texture0") == 0) return &k_texture0;
    if (strcmp(name, "texture1") == 0) return &k_texture1;
    if (strcmp(name, "uTint") == 0) return &k_uTint;
    if (strcmp(name, "uTime") == 0) return &k_uTime;
    if (strcmp(name, "uWeights") == 0) return &k_uWeights;
    if (strcmp(name, "uMode") == 0) return &k_uMode;
    if (strcmp(name, "uMat") == 0) return &k_uMat;
    if (strcmp(name, "uOffset") == 0) return &k_uOffset;
    return NULL;
}

unsigned int sceGxmProgramParameterGetResourceIndex(const SceGxmProgramParameter *p)
{
    return p ? p->resource : 0u;
}

unsigned int sceGxmProgramParameterGetContainerIndex(const SceGxmProgramParameter *p)
{
    return p ? p->container : 0u;
}

SceGxmParameterCategory sceGxmProgramParameterGetCategory(const SceGxmProgramParameter *p)
{
    return p ? (SceGxmParameterCategory)p->category : SCE_GXM_PARAMETER_CATEGORY_UNIFORM;
}

unsigned int sceGxmProgramParameterGetComponentCount(const SceGxmProgramParameter *p)
{
    return p ? p->components : 0u;
}

unsigned int sceGxmProgramParameterGetArraySize(const SceGxmProgramParameter *p)
{
    return p ? p->array_size : 0u;
}

int sceGxmProgramCheck(const SceGxmProgram *program)
{
    return program ? 0 : -1;
}

/* ---- shader patcher ---- */

int sceGxmShaderPatcherRegisterProgram(SceGxmShaderPatcher *patcher, const SceGxmProgram *program,
                                      SceGxmShaderPatcherId *id)
{
    if (!patcher || !program || !id) {
        mock_error("RegisterProgram invalid argument");
        return -1;
    }
    m.program_count++;
    *id = (SceGxmShaderPatcherId)(uintptr_t)(0x100u + (unsigned)m.program_count);
    return 0;
}

int sceGxmShaderPatcherUnregisterProgram(SceGxmShaderPatcher *patcher, SceGxmShaderPatcherId id)
{
    if (!patcher || !id) {
        mock_error("UnregisterProgram invalid argument");
        return -1;
    }
    m.unregister_count++;
    return 0;
}

static unsigned int format_size(uint8_t format)
{
    switch (format) {
        case SCE_GXM_ATTRIBUTE_FORMAT_U8:
        case SCE_GXM_ATTRIBUTE_FORMAT_S8:
        case SCE_GXM_ATTRIBUTE_FORMAT_U8N:
        case SCE_GXM_ATTRIBUTE_FORMAT_S8N:
            return 1u;
        case SCE_GXM_ATTRIBUTE_FORMAT_U16:
        case SCE_GXM_ATTRIBUTE_FORMAT_S16:
        case SCE_GXM_ATTRIBUTE_FORMAT_U16N:
        case SCE_GXM_ATTRIBUTE_FORMAT_S16N:
        case SCE_GXM_ATTRIBUTE_FORMAT_F16:
            return 2u;
        case SCE_GXM_ATTRIBUTE_FORMAT_F32:
            return 4u;
        default:
            return 0u;
    }
}

int sceGxmShaderPatcherCreateVertexProgram(SceGxmShaderPatcher *patcher, SceGxmShaderPatcherId id,
                                           const SceGxmVertexAttribute *attributes,
                                           unsigned int attributeCount,
                                           const SceGxmVertexStream *streams,
                                           unsigned int streamCount,
                                           SceGxmVertexProgram **vertexProgram)
{
    if (!patcher || !id || !attributes || attributeCount == 0 || !streams || streamCount == 0 ||
        !vertexProgram) {
        mock_error("CreateVertexProgram invalid argument");
        return -1;
    }
    if (streamCount > 1) mock_error("CreateVertexProgram uses %u streams", streamCount);
    uint16_t stride = streams[0].stride;
    if (stride == 0) mock_error("CreateVertexProgram stride 0");

    for (unsigned int i = 0; i < attributeCount; i++) {
        const SceGxmVertexAttribute *a = &attributes[i];
        unsigned int size = format_size(a->format);
        if (size == 0 || a->componentCount == 0 || a->componentCount > 4) {
            mock_error("CreateVertexProgram bad attribute format/count");
            continue;
        }
        if ((unsigned int)a->offset + size * a->componentCount > stride) {
            mock_error("CreateVertexProgram attribute exceeds stride");
        }
        if (a->streamIndex != 0) mock_error("CreateVertexProgram non-zero stream index");
    }

    if (m.vp_count < (int)(sizeof(m.vps) / sizeof(m.vps[0]))) {
        MockVP *vp = &m.vps[m.vp_count];
        memset(vp, 0, sizeof(*vp));
        vp->stride = stride;
        vp->attr_count = (int)attributeCount;
        for (unsigned int i = 0; i < attributeCount && i < 4; i++) {
            vp->attrs[i].offset = attributes[i].offset;
            vp->attrs[i].format = attributes[i].format;
            vp->attrs[i].components = attributes[i].componentCount;
        }
    }
    m.vp_count++;
    *vertexProgram = (SceGxmVertexProgram *)(uintptr_t)(0x200u + (unsigned)m.vp_count);
    return 0;
}

int sceGxmShaderPatcherCreateFragmentProgram(SceGxmShaderPatcher *patcher, SceGxmShaderPatcherId id,
                                             SceGxmOutputRegisterFormat outputFormat,
                                             SceGxmMultisampleMode multisampleMode,
                                             const SceGxmBlendInfo *blendInfo,
                                             const SceGxmProgram *vertexProgram,
                                             SceGxmFragmentProgram **fragmentProgram)
{
    (void)id;
    (void)outputFormat;
    (void)multisampleMode;
    if (!patcher || !vertexProgram || !fragmentProgram) {
        mock_error("CreateFragmentProgram invalid argument");
        return -1;
    }
    void *handle = (void *)(uintptr_t)(0x300u + (unsigned)(m.fp_count + 1));
    if (m.fp_count < (int)(sizeof(m.fps) / sizeof(m.fps[0]))) {
        memset(&m.fps[m.fp_count], 0, sizeof(m.fps[m.fp_count]));
        m.fps[m.fp_count].handle = handle;
        m.fps[m.fp_count].has_blend = blendInfo != NULL;
        if (blendInfo) m.fps[m.fp_count].blend = *blendInfo;
    }
    m.fp_count++;
    if (blendInfo) m.frag_with_blend++;
    else m.frag_without_blend++;
    *fragmentProgram = (SceGxmFragmentProgram *)handle;
    return 0;
}

int sceGxmShaderPatcherReleaseVertexProgram(SceGxmShaderPatcher *patcher,
                                            SceGxmVertexProgram *vertexProgram)
{
    if (!patcher || !vertexProgram) {
        mock_error("ReleaseVertexProgram invalid argument");
        return -1;
    }
    m.vp_release_count++;
    return 0;
}

int sceGxmShaderPatcherReleaseFragmentProgram(SceGxmShaderPatcher *patcher,
                                              SceGxmFragmentProgram *fragmentProgram)
{
    if (!patcher || !fragmentProgram) {
        mock_error("ReleaseFragmentProgram invalid argument");
        return -1;
    }
    m.fp_release_count++;
    return 0;
}

/* ---- state and draw ---- */

void sceGxmSetVertexProgram(SceGxmContext *context, const SceGxmVertexProgram *vertexProgram)
{
    (void)context;
    m.vp_sets++;
    if (!vertexProgram) mock_error("SetVertexProgram NULL");
    m.cur_vp = vertexProgram;
}

void sceGxmSetFragmentProgram(SceGxmContext *context, const SceGxmFragmentProgram *fragmentProgram)
{
    (void)context;
    m.fp_sets++;
    if (!fragmentProgram) mock_error("SetFragmentProgram NULL");
    m.cur_fp = fragmentProgram;
}

int sceGxmSetVertexStream(SceGxmContext *context, unsigned int streamIndex, const void *streamData)
{
    (void)context;
    m.stream_sets++;
    if (streamIndex != 0) mock_error("SetVertexStream non-zero index");
    if (!streamData) {
        mock_error("SetVertexStream NULL");
        return -1;
    }
    if (m.buffer_count > 0 && !buffer_contains(streamData)) {
        mock_error("SetVertexStream outside registered buffers");
        return -1;
    }
    m.cur_stream = streamData;
    return 0;
}

int sceGxmSetFragmentTexture(SceGxmContext *context, unsigned int textureIndex,
                             const SceGxmTexture *texture)
{
    (void)context;
    if (textureIndex > 1u) mock_error("SetFragmentTexture index %u unsupported", textureIndex);
    if (!texture) {
        mock_error("SetFragmentTexture NULL");
        return -1;
    }
    if (texture->words[0] != 0x54584554u) mock_error("SetFragmentTexture uninitialized texture");
    if (textureIndex == 1u) {
        m.texture2_binds++;
        m.last_texture2 = texture;
    } else {
        m.texture_binds++;
        m.last_texture = texture;
    }
    return 0;
}

int sceGxmTextureInitSwizzled(SceGxmTexture *texture, const void *data, SceGxmTextureFormat texFormat,
                              unsigned int width, unsigned int height, unsigned int mipCount)
{
    if (!texture || !data || width == 0u || height == 0u || mipCount == 0u) {
        mock_error("TextureInitSwizzled invalid argument");
        return -1;
    }
    if ((width & (width - 1u)) != 0u || (height & (height - 1u)) != 0u) {
        mock_error("TextureInitSwizzled NPOT dimensions");
        return -1;
    }
    texture->words[0] = 0x54584554u;
    texture->words[1] = ((uint32_t)height << 16) | (width & 0xFFFFu);
    texture->words[2] = (uint32_t)mipCount;
    texture->words[3] = (uint32_t)texFormat | 1u;
    m.texture_swizzled++;
    m.last_tex_format = (unsigned)texFormat;
    return 0;
}

int sceGxmTextureInitLinear(SceGxmTexture *texture, const void *data, SceGxmTextureFormat texFormat,
                            unsigned int width, unsigned int height, unsigned int mipCount)
{
    if (!texture || !data || width == 0u || height == 0u || mipCount == 0u) {
        mock_error("TextureInitLinear invalid argument");
        return -1;
    }
    if (width > 4096u || height > 4096u) {
        mock_error("TextureInitLinear dimensions over 4096");
        return -1;
    }
    texture->words[0] = 0x54584554u;
    texture->words[1] = ((uint32_t)height << 16) | (width & 0xFFFFu);
    texture->words[2] = (uint32_t)mipCount;
    texture->words[3] = (uint32_t)texFormat;
    m.texture_linear++;
    m.last_tex_format = (unsigned)texFormat;
    return 0;
}

int sceGxmTextureInitCube(SceGxmTexture *texture, const void *data, SceGxmTextureFormat texFormat,
                          unsigned int width, unsigned int height, unsigned int mipCount)
{
    if (!texture || !data || width == 0u || height == 0u || mipCount == 0u || width != height) {
        mock_error("TextureInitCube invalid argument");
        return -1;
    }
    if (width > 4096u || (width & (width - 1u)) != 0u) {
        mock_error("TextureInitCube requires POT dimensions");
        return -1;
    }
    texture->words[0] = 0x54584554u;
    texture->words[1] = ((uint32_t)height << 16) | (width & 0xFFFFu);
    texture->words[2] = (uint32_t)mipCount;
    texture->words[3] = (uint32_t)texFormat | 2u;
    m.texture_swizzled++;
    m.last_tex_format = (unsigned)texFormat;
    return 0;
}

int sceGxmTextureValidate(const SceGxmTexture *texture)
{
    m.texture_validate++;
    if (!texture || texture->words[0] != 0x54584554u) return -1;
    return 0;
}

int sceGxmTextureSetMinFilter(SceGxmTexture *texture, SceGxmTextureFilter minFilter)
{
    if (!texture) return -1;
    m.tex_min_filter = (int)minFilter;
    return 0;
}

int sceGxmTextureSetMagFilter(SceGxmTexture *texture, SceGxmTextureFilter magFilter)
{
    if (!texture) return -1;
    m.tex_mag_filter = (int)magFilter;
    return 0;
}

int sceGxmTextureSetMipFilter(SceGxmTexture *texture, SceGxmTextureMipFilter mipFilter)
{
    if (!texture) return -1;
    m.tex_mip_filter = (int)mipFilter;
    return 0;
}

int sceGxmTextureSetUAddrMode(SceGxmTexture *texture, SceGxmTextureAddrMode addrMode)
{
    if (!texture) return -1;
    m.tex_u_addr = (int)addrMode;
    return 0;
}

int sceGxmTextureSetVAddrMode(SceGxmTexture *texture, SceGxmTextureAddrMode addrMode)
{
    if (!texture) return -1;
    m.tex_v_addr = (int)addrMode;
    return 0;
}

int sceGxmTextureSetMipmapCount(SceGxmTexture *texture, unsigned int mipCount)
{
    if (!texture) return -1;
    m.tex_mip_count = (int)mipCount;
    if (mipCount) texture->words[2] = mipCount;
    return 0;
}

int sceGxmReserveVertexDefaultUniformBuffer(SceGxmContext *context, void **uniformBuffer)
{
    (void)context;
    if (!uniformBuffer) {
        mock_error("ReserveVertexDefaultUniformBuffer NULL");
        return -1;
    }
    m.uniform_reserves++;
    *uniformBuffer = m.vbuf;
    return 0;
}

int sceGxmReserveFragmentDefaultUniformBuffer(SceGxmContext *context, void **uniformBuffer)
{
    (void)context;
    if (!uniformBuffer) {
        mock_error("ReserveFragmentDefaultUniformBuffer NULL");
        return -1;
    }
    m.uniform_reserves++;
    *uniformBuffer = m.fbuf;
    return 0;
}

int sceGxmSetUniformDataF(void *uniformBuffer, const SceGxmProgramParameter *parameter,
                          unsigned int componentOffset, unsigned int componentCount,
                          const float *sourceData)
{
    if (!uniformBuffer || !parameter || !sourceData) {
        mock_error("SetUniformDataF NULL argument");
        return -1;
    }
    if (componentOffset != 0 || componentCount == 0 || componentCount > 16) {
        mock_error("SetUniformDataF bad range");
        return -1;
    }
    if (parameter->name && strcmp(parameter->name, "uScreen") == 0) {
        if (uniformBuffer != m.vbuf) mock_error("uScreen written to wrong buffer");
        for (unsigned int i = 0; i < componentCount && i < 4; i++) m.u_screen[i] = sourceData[i];
        m.u_screen_set = 1;
    } else if (parameter->name && strcmp(parameter->name, "uClearColor") == 0) {
        if (uniformBuffer != m.fbuf) mock_error("uClearColor written to wrong buffer");
        for (unsigned int i = 0; i < componentCount && i < 4; i++) m.u_clear[i] = sourceData[i];
        m.u_clear_set = 1;
    } else if (parameter->name && strcmp(parameter->name, "uEffect") == 0) {
        if (uniformBuffer != m.fbuf) mock_error("uEffect written to wrong buffer");
        for (unsigned int i = 0; i < componentCount && i < 4; i++) m.u_effect[i] = sourceData[i];
        m.u_effect_set = 1;
    } else if (parameter->name && strcmp(parameter->name, "uTexSize") == 0) {
        if (uniformBuffer != m.fbuf) mock_error("uTexSize written to wrong buffer");
        for (unsigned int i = 0; i < componentCount && i < 4; i++) m.u_tex_size[i] = sourceData[i];
        m.u_tex_size_set = 1;
    } else if (parameter->name && strcmp(parameter->name, "uTransition") == 0) {
        if (uniformBuffer != m.fbuf) mock_error("uTransition written to wrong buffer");
        for (unsigned int i = 0; i < componentCount && i < 4; i++) m.u_transition[i] = sourceData[i];
        m.u_transition_set = 1;
    } else if (parameter->name && strcmp(parameter->name, "uGrade") == 0) {
        if (uniformBuffer != m.fbuf) mock_error("uGrade written to wrong buffer");
        for (unsigned int i = 0; i < componentCount && i < 4; i++) m.u_grade[i] = sourceData[i];
        m.u_grade_set = 1;
    } else if (parameter->name && (strcmp(parameter->name, "uTint") == 0 ||
               strcmp(parameter->name, "uTime") == 0 || strcmp(parameter->name, "uWeights") == 0 ||
               strcmp(parameter->name, "uMode") == 0 || strcmp(parameter->name, "uMat") == 0 ||
               strcmp(parameter->name, "uOffset") == 0)) {
        int is_vs = strcmp(parameter->name, "uOffset") == 0;
        if (uniformBuffer != (is_vs ? m.vbuf : m.fbuf)) mock_error("custom uniform wrong buffer");
        int idx = -1;
        for (int i = 0; i < m.custom_u_count; i++) {
            if (strcmp(m.custom_u[i].name, parameter->name) == 0) { idx = i; break; }
        }
        if (idx < 0 && m.custom_u_count < 8) {
            idx = m.custom_u_count++;
            memset(&m.custom_u[idx], 0, sizeof(m.custom_u[idx]));
            snprintf(m.custom_u[idx].name, sizeof(m.custom_u[idx].name), "%s", parameter->name);
        }
        if (idx >= 0) {
            memset(m.custom_u[idx].data, 0, sizeof(m.custom_u[idx].data));
            for (unsigned int i = 0; i < componentCount && i < 16; i++) m.custom_u[idx].data[i] = sourceData[i];
            m.custom_u[idx].count = componentCount;
            m.custom_u[idx].set = 1;
        }
    } else {
        mock_error("SetUniformDataF unknown uniform");
    }
    return 0;
}

int sceGxmDraw(SceGxmContext *context, SceGxmPrimitiveType primType, SceGxmIndexFormat indexType,
               const void *indexData, unsigned int indexCount)
{
    (void)context;
    if (primType != SCE_GXM_PRIMITIVE_TRIANGLES) mock_error("Draw non-triangle primitive");
    if (indexType != SCE_GXM_INDEX_FORMAT_U16) mock_error("Draw non-U16 index format");
    if (!m.cur_vp || !m.cur_fp) mock_error("Draw without program");
    if (!m.cur_stream) mock_error("Draw without vertex stream");
    if (!indexData) mock_error("Draw NULL index data");
    else if (m.buffer_count > 0 && !buffer_contains(indexData)) mock_error("Draw index outside buffers");
    if (indexCount == 0) mock_error("Draw zero indices");
    if (indexCount > 96000u) mock_error("Draw index count %u exceeds static IB", indexCount);
    if (m.draws < 64) {
        m.draw[m.draws].index_count = indexCount;
        m.draw[m.draws].index_data = indexData;
        m.draw[m.draws].stream = m.cur_stream;
    }
    m.draws++;
    return 0;
}

void sceGxmSetViewportEnable(SceGxmContext *context, SceGxmViewportMode enable)
{
    (void)context;
    if (enable != SCE_GXM_VIEWPORT_ENABLED) mock_error("Viewport not enabled");
}

void sceGxmSetViewport(SceGxmContext *context, float xOffset, float xScale, float yOffset,
                       float yScale, float zOffset, float zScale)
{
    (void)context;
    (void)xOffset;
    (void)xScale;
    (void)yOffset;
    (void)yScale;
    (void)zOffset;
    (void)zScale;
    m.viewport_calls++;
}

void sceGxmSetCullMode(SceGxmContext *context, SceGxmCullMode mode)
{
    (void)context;
    m.cull_calls++;
    if (mode != SCE_GXM_CULL_NONE && mode != SCE_GXM_CULL_CW && mode != SCE_GXM_CULL_CCW)
        mock_error("SetCullMode bad mode");
}

void sceGxmSetTwoSidedEnable(SceGxmContext *context, SceGxmTwoSidedMode enable)
{
    (void)context;
    m.two_sided_calls++;
    if (enable != SCE_GXM_TWO_SIDED_DISABLED && enable != SCE_GXM_TWO_SIDED_ENABLED)
        mock_error("SetTwoSidedEnable bad mode");
}

void sceGxmSetFrontDepthWriteEnable(SceGxmContext *context, SceGxmDepthWriteMode enable)
{
    (void)context;
    m.depth_write_calls++;
    if (enable != SCE_GXM_DEPTH_WRITE_DISABLED && enable != SCE_GXM_DEPTH_WRITE_ENABLED)
        mock_error("SetFrontDepthWriteEnable bad mode");
}

void sceGxmSetBackDepthWriteEnable(SceGxmContext *context, SceGxmDepthWriteMode enable)
{
    (void)context;
    m.depth_write_calls++;
    if (enable != SCE_GXM_DEPTH_WRITE_DISABLED && enable != SCE_GXM_DEPTH_WRITE_ENABLED)
        mock_error("SetBackDepthWriteEnable bad mode");
}

void sceGxmSetFrontDepthFunc(SceGxmContext *context, SceGxmDepthFunc depthFunc)
{
    (void)context;
    m.depth_func_calls++;
    if (depthFunc > SCE_GXM_DEPTH_FUNC_ALWAYS) mock_error("SetFrontDepthFunc bad mode");
}

void sceGxmSetBackDepthFunc(SceGxmContext *context, SceGxmDepthFunc depthFunc)
{
    (void)context;
    m.depth_func_calls++;
    if (depthFunc > SCE_GXM_DEPTH_FUNC_ALWAYS) mock_error("SetBackDepthFunc bad mode");
}

void sceGxmSetFrontStencilFunc(SceGxmContext *context, SceGxmStencilFunc func,
                               SceGxmStencilOp stencilFail, SceGxmStencilOp depthFail,
                               SceGxmStencilOp depthPass, unsigned char compareMask,
                               unsigned char writeMask)
{
    (void)context;
    (void)compareMask;
    (void)writeMask;
    if (m.stencil_event_count < 16) {
        int i = m.stencil_event_count++;
        m.stencil_events[i].func = func;
        m.stencil_events[i].sfail = stencilFail;
        m.stencil_events[i].dfail = depthFail;
        m.stencil_events[i].dpass = depthPass;
        m.stencil_events[i].ref = m.stencil_ref;
    } else {
        m.stencil_event_count++;
    }
    if (func > SCE_GXM_STENCIL_FUNC_ALWAYS) mock_error("SetFrontStencilFunc bad func");
}

void sceGxmSetBackStencilFunc(SceGxmContext *context, SceGxmStencilFunc func,
                              SceGxmStencilOp stencilFail, SceGxmStencilOp depthFail,
                              SceGxmStencilOp depthPass, unsigned char compareMask,
                              unsigned char writeMask)
{
    (void)context;
    (void)compareMask;
    (void)writeMask;
    if (func > SCE_GXM_STENCIL_FUNC_ALWAYS) mock_error("SetBackStencilFunc bad func");
    (void)stencilFail;
    (void)depthFail;
    (void)depthPass;
}

void sceGxmSetFrontStencilRef(SceGxmContext *context, unsigned int sref)
{
    (void)context;
    m.stencil_ref_calls++;
    m.stencil_ref = sref;
}

void sceGxmSetBackStencilRef(SceGxmContext *context, unsigned int sref)
{
    (void)context;
    (void)sref;
}

int gxm_mock_stencil_event_count(void) { return m.stencil_event_count; }
int gxm_mock_stencil_event(int index, int *func, int *sfail, int *dfail, int *dpass)
{
    if (index < 0 || index >= m.stencil_event_count || index >= 16) return 0;
    if (func) *func = (int)m.stencil_events[index].func;
    if (sfail) *sfail = (int)m.stencil_events[index].sfail;
    if (dfail) *dfail = (int)m.stencil_events[index].dfail;
    if (dpass) *dpass = (int)m.stencil_events[index].dpass;
    return 1;
}
int gxm_mock_stencil_event_ref(int index)
{
    if (index < 0 || index >= m.stencil_event_count || index >= 16) return -1;
    return (int)m.stencil_events[index].ref;
}
int gxm_mock_stencil_ref_calls(void) { return m.stencil_ref_calls; }
int gxm_mock_cull_calls(void) { return m.cull_calls; }
int gxm_mock_texture_swizzled_count(void) { return m.texture_swizzled; }
int gxm_mock_texture_linear_count(void) { return m.texture_linear; }
unsigned gxm_mock_last_texture_format(void) { return m.last_tex_format; }
int gxm_mock_texture_bind_calls(void) { return m.texture_binds; }
int gxm_mock_texture2_bind_calls(void) { return m.texture2_binds; }
int gxm_mock_texture_validate_calls(void) { return m.texture_validate; }
int gxm_mock_texture_min_filter(void) { return m.tex_min_filter; }
int gxm_mock_texture_mag_filter(void) { return m.tex_mag_filter; }
int gxm_mock_texture_mip_filter(void) { return m.tex_mip_filter; }
int gxm_mock_texture_u_addr(void) { return m.tex_u_addr; }
int gxm_mock_texture_v_addr(void) { return m.tex_v_addr; }
int gxm_mock_texture_mip_count(void) { return m.tex_mip_count; }
int gxm_mock_depth_write_calls(void) { return m.depth_write_calls; }
int gxm_mock_depth_func_calls(void) { return m.depth_func_calls; }
unsigned int gxm_mock_stencil_ref_value(void) { return m.stencil_ref; }

/* ---- render targets and scenes ---- */

int sceGxmGetRenderTargetMemSize(const SceGxmRenderTargetParams *params, unsigned int *driverMemSize)
{
    if (!params || !driverMemSize) {
        mock_error("GetRenderTargetMemSize invalid argument");
        return -1;
    }
    *driverMemSize = (unsigned int)params->width * (unsigned int)params->height * 4u *
                     (unsigned int)params->scenesPerFrame;
    return 0;
}

int sceGxmCreateRenderTarget(const SceGxmRenderTargetParams *params, SceGxmRenderTarget **renderTarget)
{
    if (!params || !renderTarget) {
        mock_error("CreateRenderTarget invalid argument");
        return -1;
    }
    if (params->width < 1 || params->width > 4096 || params->height < 1 || params->height > 4096) {
        mock_error("CreateRenderTarget size %ux%u", params->width, params->height);
        return -1;
    }
    if (params->scenesPerFrame < 1 || params->scenesPerFrame > 8) {
        mock_error("CreateRenderTarget scenesPerFrame %u", params->scenesPerFrame);
        return -1;
    }
    m.rt_creates++;
    m.rt_width = params->width;
    m.rt_height = params->height;
    m.rt_scenes = params->scenesPerFrame;
    *renderTarget = (SceGxmRenderTarget *)(uintptr_t)(0x500u + (unsigned)m.rt_creates);
    return 0;
}

int sceGxmDestroyRenderTarget(SceGxmRenderTarget *renderTarget)
{
    if (!renderTarget) {
        mock_error("DestroyRenderTarget NULL");
        return -1;
    }
    m.rt_destroys++;
    return 0;
}

int sceGxmColorSurfaceInit(SceGxmColorSurface *surface, SceGxmColorFormat colorFormat,
                           SceGxmColorSurfaceType surfaceType, SceGxmColorSurfaceScaleMode scaleMode,
                           SceGxmOutputRegisterSize outputRegisterSize, unsigned int width,
                           unsigned int height, unsigned int strideInPixels, void *data)
{
    (void)scaleMode;
    (void)outputRegisterSize;
    if (!surface || !data || width == 0u || height == 0u) {
        mock_error("ColorSurfaceInit invalid argument");
        return -1;
    }
    if (colorFormat != SCE_GXM_COLOR_FORMAT_A8B8G8R8) mock_error("ColorSurfaceInit format");
    if (surfaceType != SCE_GXM_COLOR_SURFACE_LINEAR) mock_error("ColorSurfaceInit type");
    if (strideInPixels < width || (strideInPixels & 1u) != 0u) {
        mock_error("ColorSurfaceInit bad stride %u (width %u)", strideInPixels, width);
        return -1;
    }
    if (((uintptr_t)data & 3u) != 0u) mock_error("ColorSurfaceInit misaligned data");
    m.color_calls++;
    m.color_width = width;
    m.color_height = height;
    m.color_stride = strideInPixels;
    return 0;
}

int sceGxmDepthStencilSurfaceInit(SceGxmDepthStencilSurface *surface,
                                  SceGxmDepthStencilFormat depthStencilFormat,
                                  SceGxmDepthStencilSurfaceType surfaceType,
                                  unsigned int strideInSamples, void *depthData, void *stencilData)
{
    (void)stencilData;
    if (!surface || !depthData || strideInSamples == 0u) {
        mock_error("DepthStencilSurfaceInit invalid argument");
        return -1;
    }
    if (depthStencilFormat != SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24) mock_error("DepthStencilSurfaceInit format");
    if (surfaceType != SCE_GXM_DEPTH_STENCIL_SURFACE_TILED) mock_error("DepthStencilSurfaceInit type");
    if ((strideInSamples & 31u) != 0u) mock_error("DepthStencilSurfaceInit stride %u not aligned 32", strideInSamples);
    m.depth_calls++;
    m.depth_stride = strideInSamples;
    return 0;
}

void sceGxmDepthStencilSurfaceSetBackgroundDepth(SceGxmDepthStencilSurface *surface, float backgroundDepth)
{
    if (!surface) {
        mock_error("SetBackgroundDepth NULL");
        return;
    }
    m.depth_bg_depth = backgroundDepth;
}

void sceGxmDepthStencilSurfaceSetBackgroundStencil(SceGxmDepthStencilSurface *surface, unsigned char backgroundStencil)
{
    if (!surface) {
        mock_error("SetBackgroundStencil NULL");
        return;
    }
    m.depth_bg_stencil = backgroundStencil;
}

int sceGxmBeginScene(SceGxmContext *context, unsigned int flags, const SceGxmRenderTarget *renderTarget,
                     const SceGxmValidRegion *validRegion, SceGxmSyncObject *vertexSyncObject,
                     SceGxmSyncObject *fragmentSyncObject, const SceGxmColorSurface *colorSurface,
                     const SceGxmDepthStencilSurface *depthStencil)
{
    (void)flags;
    (void)validRegion;
    (void)vertexSyncObject;
    (void)fragmentSyncObject;
    if (!context || !renderTarget || !colorSurface) {
        mock_error("BeginScene invalid argument");
        return -1;
    }
    if (m.scene_open) mock_error("BeginScene while a scene is open");
    if (!depthStencil) mock_error("BeginScene without depth/stencil surface");
    int idx = m.scene_begins;
    if (idx < 32) {
        m.scene_targets[idx] = renderTarget;
        m.scene_has_depth[idx] = depthStencil != NULL;
    }
    m.scene_begins++;
    m.scene_open = 1;
    return 0;
}

int sceGxmEndScene(SceGxmContext *context, const SceGxmNotification *vertexNotification,
                   const SceGxmNotification *fragmentNotification)
{
    (void)vertexNotification;
    if (!context) {
        mock_error("EndScene invalid argument");
        return -1;
    }
    if (!m.scene_open) mock_error("EndScene without an open scene");
    m.scene_open = 0;
    m.scene_ends++;
    m.last_end_fragment_note = fragmentNotification;
    return 0;
}

int gxm_mock_fp_count(void) { return m.fp_count; }
const void *gxm_mock_current_fp(void) { return m.cur_fp; }
int gxm_mock_fp_blend(const void *fp, int *colorMask, int *colorFunc, int *alphaFunc,
                      int *colorSrc, int *colorDst, int *alphaSrc, int *alphaDst)
{
    for (int i = 0; i < m.fp_count && i < 64; i++) {
        if (m.fps[i].handle == fp) {
            if (!m.fps[i].has_blend) return 0;
            if (colorMask) *colorMask = (int)m.fps[i].blend.colorMask;
            if (colorFunc) *colorFunc = (int)m.fps[i].blend.colorFunc;
            if (alphaFunc) *alphaFunc = (int)m.fps[i].blend.alphaFunc;
            if (colorSrc) *colorSrc = (int)m.fps[i].blend.colorSrc;
            if (colorDst) *colorDst = (int)m.fps[i].blend.colorDst;
            if (alphaSrc) *alphaSrc = (int)m.fps[i].blend.alphaSrc;
            if (alphaDst) *alphaDst = (int)m.fps[i].blend.alphaDst;
            return 1;
        }
    }
    return -1;
}
int gxm_mock_rt_create_calls(void) { return m.rt_creates; }
int gxm_mock_rt_destroy_calls(void) { return m.rt_destroys; }
unsigned gxm_mock_rt_width(void) { return m.rt_width; }
unsigned gxm_mock_rt_height(void) { return m.rt_height; }
unsigned gxm_mock_rt_scenes(void) { return m.rt_scenes; }
unsigned gxm_mock_color_width(void) { return m.color_width; }
unsigned gxm_mock_color_height(void) { return m.color_height; }
unsigned gxm_mock_color_stride(void) { return m.color_stride; }
unsigned gxm_mock_depth_stride(void) { return m.depth_stride; }
float gxm_mock_depth_bg_depth(void) { return m.depth_bg_depth; }
int gxm_mock_depth_bg_stencil(void) { return m.depth_bg_stencil; }
int gxm_mock_scene_begins(void) { return m.scene_begins; }
int gxm_mock_scene_ends(void) { return m.scene_ends; }
const void *gxm_mock_scene_target(int index)
{
    if (index < 0 || index >= m.scene_begins || index >= 32) return NULL;
    return m.scene_targets[index];
}
int gxm_mock_scene_has_depth(int index)
{
    if (index < 0 || index >= m.scene_begins || index >= 32) return 0;
    return m.scene_has_depth[index];
}

void v2d__gfx_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "gfx-mock: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
}
