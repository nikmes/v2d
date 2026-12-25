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
    int texture_validate;
    int tex_min_filter;
    int tex_mag_filter;
    int tex_mip_filter;
    int tex_u_addr;
    int tex_v_addr;
    int tex_mip_count;
    const SceGxmTexture *last_texture;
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

/* ---- parameter lookup by name ---- */

static const SceGxmProgramParameter k_aPosition = { "aPosition", 0, 14, 0 };
static const SceGxmProgramParameter k_aPos = { "aPos", 0, 14, 0 };
static const SceGxmProgramParameter k_aUV = { "aUV", 1, 14, 0 };
static const SceGxmProgramParameter k_aColor = { "aColor", 2, 14, 0 };
static const SceGxmProgramParameter k_uScreen = { "uScreen", 0, 14, 0 };
static const SceGxmProgramParameter k_uClearColor = { "uClearColor", 0, 14, 0 };
static const SceGxmProgramParameter k_uTex = { "uTex", 0, 0, SCE_GXM_PARAMETER_CATEGORY_SAMPLER };

const SceGxmProgramParameter *sceGxmProgramFindParameterByName(const SceGxmProgram *program,
                                                              const char *name)
{
    (void)program;
    if (!name) return NULL;
    if (strcmp(name, "aPosition") == 0) return &k_aPosition;
    if (strcmp(name, "aPos") == 0) return &k_aPos;
    if (strcmp(name, "aUV") == 0) return &k_aUV;
    if (strcmp(name, "aColor") == 0) return &k_aColor;
    if (strcmp(name, "uScreen") == 0) return &k_uScreen;
    if (strcmp(name, "uClearColor") == 0) return &k_uClearColor;
    if (strcmp(name, "uTex") == 0) return &k_uTex;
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
    if (blendInfo) m.frag_with_blend++;
    else m.frag_without_blend++;
    *fragmentProgram = (SceGxmFragmentProgram *)(uintptr_t)(0x300u + (unsigned)m.frag_with_blend +
                                                           (unsigned)m.frag_without_blend);
    return 0;
}

int sceGxmShaderPatcherReleaseVertexProgram(SceGxmShaderPatcher *patcher,
                                            SceGxmVertexProgram *vertexProgram)
{
    if (!patcher || !vertexProgram) {
        mock_error("ReleaseVertexProgram invalid argument");
        return -1;
    }
    return 0;
}

int sceGxmShaderPatcherReleaseFragmentProgram(SceGxmShaderPatcher *patcher,
                                              SceGxmFragmentProgram *fragmentProgram)
{
    if (!patcher || !fragmentProgram) {
        mock_error("ReleaseFragmentProgram invalid argument");
        return -1;
    }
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
    if (textureIndex != 0u) mock_error("SetFragmentTexture non-zero index");
    if (!texture) {
        mock_error("SetFragmentTexture NULL");
        return -1;
    }
    if (texture->words[0] != 0x54584554u) mock_error("SetFragmentTexture uninitialized texture");
    m.texture_binds++;
    m.last_texture = texture;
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
    if (componentOffset != 0 || componentCount == 0 || componentCount > 4) {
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
int gxm_mock_texture_bind_calls(void) { return m.texture_binds; }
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

void v2d__gfx_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "gfx-mock: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
}
