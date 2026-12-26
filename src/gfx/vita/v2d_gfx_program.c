#include "v2d_gfx.h"

#include <stdlib.h>
#include <string.h>

static SceGxmShaderPatcher *s_patcher;
static SceGxmShaderPatcherId s_ids[9]; /* quad_v, solid_f, clear_v, clear_f, rgba_f, mask_f, effect_f, transition_f, grade_f */
static V2dGfxProgram s_programs[V2D_PROG_COUNT][V2D_BLEND_COUNT];
static SceGxmVertexProgram *s_clear_vp;
static SceGxmVertexProgram *s_quad_vp;
static const SceGxmProgram *s_quad_v_prog;
static int s_ready;

static void v2d__gfx_custom_reset_table(void);

static const SceGxmBlendInfo k_blend_alpha = {
    .colorMask = SCE_GXM_COLOR_MASK_ALL,
    .colorFunc = SCE_GXM_BLEND_FUNC_ADD,
    .alphaFunc = SCE_GXM_BLEND_FUNC_ADD,
    .colorSrc = SCE_GXM_BLEND_FACTOR_ONE,
    .colorDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
    .alphaSrc = SCE_GXM_BLEND_FACTOR_ONE,
    .alphaDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
};

static const SceGxmBlendInfo k_blend_additive = {
    .colorMask = SCE_GXM_COLOR_MASK_ALL,
    .colorFunc = SCE_GXM_BLEND_FUNC_ADD,
    .alphaFunc = SCE_GXM_BLEND_FUNC_ADD,
    .colorSrc = SCE_GXM_BLEND_FACTOR_ONE,
    .colorDst = SCE_GXM_BLEND_FACTOR_ONE,
    .alphaSrc = SCE_GXM_BLEND_FACTOR_ONE,
    .alphaDst = SCE_GXM_BLEND_FACTOR_ONE,
};

static const SceGxmBlendInfo k_blend_multiplied = {
    .colorMask = SCE_GXM_COLOR_MASK_ALL,
    .colorFunc = SCE_GXM_BLEND_FUNC_ADD,
    .alphaFunc = SCE_GXM_BLEND_FUNC_ADD,
    .colorSrc = SCE_GXM_BLEND_FACTOR_DST_COLOR,
    .colorDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
    .alphaSrc = SCE_GXM_BLEND_FACTOR_DST_ALPHA,
    .alphaDst = SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
};

static const SceGxmBlendInfo k_blend_add_colors = {
    .colorMask = SCE_GXM_COLOR_MASK_ALL,
    .colorFunc = SCE_GXM_BLEND_FUNC_ADD,
    .alphaFunc = SCE_GXM_BLEND_FUNC_ADD,
    .colorSrc = SCE_GXM_BLEND_FACTOR_ONE,
    .colorDst = SCE_GXM_BLEND_FACTOR_ONE,
    .alphaSrc = SCE_GXM_BLEND_FACTOR_ONE,
    .alphaDst = SCE_GXM_BLEND_FACTOR_ONE,
};

static const SceGxmBlendInfo k_blend_subtract_colors = {
    .colorMask = SCE_GXM_COLOR_MASK_ALL,
    .colorFunc = SCE_GXM_BLEND_FUNC_SUBTRACT,
    .alphaFunc = SCE_GXM_BLEND_FUNC_ADD,
    .colorSrc = SCE_GXM_BLEND_FACTOR_ONE,
    .colorDst = SCE_GXM_BLEND_FACTOR_ONE,
    .alphaSrc = SCE_GXM_BLEND_FACTOR_ONE,
    .alphaDst = SCE_GXM_BLEND_FACTOR_ONE,
};

static const SceGxmBlendInfo *const k_blend_infos[V2D_BLEND_COUNT] = {
    NULL,
    &k_blend_alpha,
    &k_blend_additive,
    &k_blend_multiplied,
    &k_blend_add_colors,
    &k_blend_subtract_colors,
};

typedef struct V2dQuadAttrDesc {
    const char *name;
    uint8_t format;
    uint8_t components;
    uint16_t offset;
    int required;
} V2dQuadAttrDesc;

static const V2dQuadAttrDesc k_quad_attrs[] = {
    { "aPos", SCE_GXM_ATTRIBUTE_FORMAT_S16, 2, 0, 1 },
    { "aUV", SCE_GXM_ATTRIBUTE_FORMAT_F16, 2, 4, 0 },
    { "aColor", SCE_GXM_ATTRIBUTE_FORMAT_U8N, 4, 8, 1 },
};

static int register_program(SceGxmShaderPatcher *patcher, const SceGxmProgram *gxp,
                            SceGxmShaderPatcherId *id)
{
    if (!gxp) {
        v2d__gfx_log("gfx: missing shader program");
        return -1;
    }
    int e = sceGxmShaderPatcherRegisterProgram(patcher, gxp, id);
    if (e < 0) {
        v2d__gfx_log("gfx: ShaderPatcherRegisterProgram failed 0x%08X", (unsigned int)e);
        return -1;
    }
    return 0;
}

static const SceGxmProgramParameter *find_default_uniform(const SceGxmProgram *gxp, const char *name)
{
    const SceGxmProgramParameter *p = sceGxmProgramFindParameterByName(gxp, name);
    if (!p) {
        v2d__gfx_log("gfx: uniform '%s' not found", name);
        return NULL;
    }
    unsigned int container = sceGxmProgramParameterGetContainerIndex(p);
    if (container != 14u) {
        v2d__gfx_log("gfx: uniform '%s' is in container %u, expected default buffer 14", name, container);
        return NULL;
    }
    return p;
}

int v2d__gfx_programs_init(SceGxmShaderPatcher *patcher, const V2dGfxShaderSet *shaders)
{
    if (!patcher || !shaders) return -1;
    if (s_ready) return 0;

    memset(s_ids, 0, sizeof(s_ids));
    memset(s_programs, 0, sizeof(s_programs));
    v2d__gfx_custom_reset_table();
    s_clear_vp = NULL;
    s_quad_vp = NULL;
    s_quad_v_prog = NULL;
    s_patcher = patcher;

    if (!shaders->quad_v || !shaders->solid_f || !shaders->clear_v || !shaders->clear_f ||
        !shaders->rgba_f || !shaders->mask_f || !shaders->effect_f ||
        !shaders->transition_f || !shaders->grade_f) {
        v2d__gfx_log("gfx: incomplete shader set");
        return -1;
    }
    s_quad_v_prog = shaders->quad_v;

    if (register_program(patcher, shaders->quad_v, &s_ids[0]) < 0) goto fail;
    if (register_program(patcher, shaders->solid_f, &s_ids[1]) < 0) goto fail;
    if (register_program(patcher, shaders->clear_v, &s_ids[2]) < 0) goto fail;
    if (register_program(patcher, shaders->clear_f, &s_ids[3]) < 0) goto fail;
    if (register_program(patcher, shaders->rgba_f, &s_ids[4]) < 0) goto fail;
    if (register_program(patcher, shaders->mask_f, &s_ids[5]) < 0) goto fail;
    if (register_program(patcher, shaders->effect_f, &s_ids[6]) < 0) goto fail;
    if (register_program(patcher, shaders->transition_f, &s_ids[7]) < 0) goto fail;
    if (register_program(patcher, shaders->grade_f, &s_ids[8]) < 0) goto fail;

    /* Clear vertex program: aPosition F32x2, stride 8. */
    const SceGxmProgramParameter *clear_pos = sceGxmProgramFindParameterByName(shaders->clear_v, "aPosition");
    if (!clear_pos) {
        v2d__gfx_log("gfx: clear_v has no aPosition attribute");
        goto fail;
    }
    SceGxmVertexAttribute clear_attr;
    memset(&clear_attr, 0, sizeof(clear_attr));
    clear_attr.streamIndex = 0;
    clear_attr.offset = 0;
    clear_attr.format = SCE_GXM_ATTRIBUTE_FORMAT_F32;
    clear_attr.componentCount = 2;
    clear_attr.regIndex = (uint16_t)sceGxmProgramParameterGetResourceIndex(clear_pos);

    SceGxmVertexStream clear_stream;
    clear_stream.stride = 8;
    clear_stream.indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;

    int e = sceGxmShaderPatcherCreateVertexProgram(patcher, s_ids[2], &clear_attr, 1,
                                                   &clear_stream, 1, &s_clear_vp);
    if (e < 0) {
        v2d__gfx_log("gfx: clear CreateVertexProgram failed 0x%08X", (unsigned int)e);
        goto fail;
    }

    e = sceGxmShaderPatcherCreateFragmentProgram(patcher, s_ids[3],
                                                 SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                 SCE_GXM_MULTISAMPLE_NONE, NULL,
                                                 shaders->clear_v,
                                                 &s_programs[V2D_PROG_CLEAR][V2D_BLEND_NONE].fp);
    if (e < 0) {
        v2d__gfx_log("gfx: clear CreateFragmentProgram failed 0x%08X", (unsigned int)e);
        goto fail;
    }
    s_programs[V2D_PROG_CLEAR][V2D_BLEND_NONE].vp = s_clear_vp;
    s_programs[V2D_PROG_CLEAR][V2D_BLEND_NONE].u_clear_color =
        find_default_uniform(shaders->clear_f, "uClearColor");
    if (!s_programs[V2D_PROG_CLEAR][V2D_BLEND_NONE].u_clear_color) goto fail;

    /* Solid vertex program: quad layout, stride 12. */
    SceGxmVertexAttribute quad_attrs[3];
    unsigned int quad_attr_count = 0;
    for (unsigned int i = 0; i < sizeof(k_quad_attrs) / sizeof(k_quad_attrs[0]); i++) {
        const V2dQuadAttrDesc *d = &k_quad_attrs[i];
        const SceGxmProgramParameter *p = sceGxmProgramFindParameterByName(shaders->quad_v, d->name);
        if (!p) {
            if (d->required) {
                v2d__gfx_log("gfx: quad_v has no %s attribute", d->name);
                goto fail;
            }
            continue;
        }
        SceGxmVertexAttribute *a = &quad_attrs[quad_attr_count++];
        memset(a, 0, sizeof(*a));
        a->streamIndex = 0;
        a->offset = d->offset;
        a->format = d->format;
        a->componentCount = d->components;
        a->regIndex = (uint16_t)sceGxmProgramParameterGetResourceIndex(p);
    }

    SceGxmVertexStream quad_stream;
    quad_stream.stride = 12;
    quad_stream.indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;

    e = sceGxmShaderPatcherCreateVertexProgram(patcher, s_ids[0], quad_attrs, quad_attr_count,
                                               &quad_stream, 1, &s_quad_vp);
    if (e < 0) {
        v2d__gfx_log("gfx: quad CreateVertexProgram failed 0x%08X", (unsigned int)e);
        goto fail;
    }

    const SceGxmProgramParameter *u_screen = find_default_uniform(shaders->quad_v, "uScreen");
    if (!u_screen) goto fail;

    for (unsigned int blend = 0; blend < V2D_BLEND_COUNT; blend++) {
        const SceGxmBlendInfo *bi = k_blend_infos[blend];
        e = sceGxmShaderPatcherCreateFragmentProgram(patcher, s_ids[1],
                                                     SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                     SCE_GXM_MULTISAMPLE_NONE, bi,
                                                     shaders->quad_v,
                                                     &s_programs[V2D_PROG_SOLID][blend].fp);
        if (e < 0) {
            v2d__gfx_log("gfx: solid CreateFragmentProgram (blend %u) failed 0x%08X",
                         blend, (unsigned int)e);
            goto fail;
        }
        s_programs[V2D_PROG_SOLID][blend].vp = s_quad_vp;
        s_programs[V2D_PROG_SOLID][blend].u_screen = u_screen;
    }

    const SceGxmProgramParameter *u_tex = sceGxmProgramFindParameterByName(shaders->rgba_f, "uTex");
    if (!u_tex) {
        v2d__gfx_log("gfx: rgba_f has no uTex sampler");
        goto fail;
    }
    if (sceGxmProgramParameterGetCategory(u_tex) != SCE_GXM_PARAMETER_CATEGORY_SAMPLER ||
        sceGxmProgramParameterGetResourceIndex(u_tex) != 0u) {
        v2d__gfx_log("gfx: rgba_f uTex is not sampler index 0 (category %u index %u)",
                     (unsigned int)sceGxmProgramParameterGetCategory(u_tex),
                     sceGxmProgramParameterGetResourceIndex(u_tex));
        goto fail;
    }

    for (unsigned int blend = 0; blend < V2D_BLEND_COUNT; blend++) {
        const SceGxmBlendInfo *bi = k_blend_infos[blend];
        e = sceGxmShaderPatcherCreateFragmentProgram(patcher, s_ids[4],
                                                     SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                     SCE_GXM_MULTISAMPLE_NONE, bi,
                                                     shaders->quad_v,
                                                     &s_programs[V2D_PROG_RGBA][blend].fp);
        if (e < 0) {
            v2d__gfx_log("gfx: rgba CreateFragmentProgram (blend %u) failed 0x%08X",
                         blend, (unsigned int)e);
            goto fail;
        }
        s_programs[V2D_PROG_RGBA][blend].vp = s_quad_vp;
        s_programs[V2D_PROG_RGBA][blend].u_screen = u_screen;
        s_programs[V2D_PROG_RGBA][blend].u_tex = u_tex;
    }

    const SceGxmProgramParameter *u_tex_mask = sceGxmProgramFindParameterByName(shaders->mask_f, "uTex");
    if (!u_tex_mask) {
        v2d__gfx_log("gfx: mask_f has no uTex sampler");
        goto fail;
    }
    if (sceGxmProgramParameterGetCategory(u_tex_mask) != SCE_GXM_PARAMETER_CATEGORY_SAMPLER ||
        sceGxmProgramParameterGetResourceIndex(u_tex_mask) != 0u) {
        v2d__gfx_log("gfx: mask_f uTex is not sampler index 0 (category %u index %u)",
                     (unsigned int)sceGxmProgramParameterGetCategory(u_tex_mask),
                     (unsigned int)sceGxmProgramParameterGetResourceIndex(u_tex_mask));
        goto fail;
    }

    for (unsigned int blend = 0; blend < V2D_BLEND_COUNT; blend++) {
        const SceGxmBlendInfo *bi = k_blend_infos[blend];
        e = sceGxmShaderPatcherCreateFragmentProgram(patcher, s_ids[5],
                                                     SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                     SCE_GXM_MULTISAMPLE_NONE, bi,
                                                     shaders->quad_v,
                                                     &s_programs[V2D_PROG_MASK][blend].fp);
        if (e < 0) {
            v2d__gfx_log("gfx: mask CreateFragmentProgram (blend %u) failed 0x%08X",
                         blend, (unsigned int)e);
            goto fail;
        }
        s_programs[V2D_PROG_MASK][blend].vp = s_quad_vp;
        s_programs[V2D_PROG_MASK][blend].u_screen = u_screen;
        s_programs[V2D_PROG_MASK][blend].u_tex = u_tex_mask;
    }

    const SceGxmProgramParameter *u_tex_effect =
        sceGxmProgramFindParameterByName(shaders->effect_f, "uTex");
    if (!u_tex_effect) {
        v2d__gfx_log("gfx: effect_f has no uTex sampler");
        goto fail;
    }
    if (sceGxmProgramParameterGetCategory(u_tex_effect) != SCE_GXM_PARAMETER_CATEGORY_SAMPLER ||
        sceGxmProgramParameterGetResourceIndex(u_tex_effect) != 0u) {
        v2d__gfx_log("gfx: effect_f uTex is not sampler index 0 (category %u index %u)",
                     (unsigned int)sceGxmProgramParameterGetCategory(u_tex_effect),
                     (unsigned int)sceGxmProgramParameterGetResourceIndex(u_tex_effect));
        goto fail;
    }
    const SceGxmProgramParameter *u_effect =
        find_default_uniform(shaders->effect_f, "uEffect");
    if (!u_effect) goto fail;
    const SceGxmProgramParameter *u_tex_size =
        find_default_uniform(shaders->effect_f, "uTexSize");
    if (!u_tex_size) goto fail;

    for (unsigned int blend = 0; blend < V2D_BLEND_COUNT; blend++) {
        const SceGxmBlendInfo *bi = k_blend_infos[blend];
        e = sceGxmShaderPatcherCreateFragmentProgram(patcher, s_ids[6],
                                                     SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                     SCE_GXM_MULTISAMPLE_NONE, bi,
                                                     shaders->quad_v,
                                                     &s_programs[V2D_PROG_EFFECT][blend].fp);
        if (e < 0) {
            v2d__gfx_log("gfx: effect CreateFragmentProgram (blend %u) failed 0x%08X",
                         blend, (unsigned int)e);
            goto fail;
        }
        s_programs[V2D_PROG_EFFECT][blend].vp = s_quad_vp;
        s_programs[V2D_PROG_EFFECT][blend].u_screen = u_screen;
        s_programs[V2D_PROG_EFFECT][blend].u_tex = u_tex_effect;
        s_programs[V2D_PROG_EFFECT][blend].u_effect = u_effect;
        s_programs[V2D_PROG_EFFECT][blend].u_tex_size = u_tex_size;
    }

    const SceGxmProgramParameter *u_tex_trans =
        sceGxmProgramFindParameterByName(shaders->transition_f, "uTex");
    if (!u_tex_trans) {
        v2d__gfx_log("gfx: transition_f has no uTex sampler");
        goto fail;
    }
    if (sceGxmProgramParameterGetCategory(u_tex_trans) != SCE_GXM_PARAMETER_CATEGORY_SAMPLER ||
        sceGxmProgramParameterGetResourceIndex(u_tex_trans) != 0u) {
        v2d__gfx_log("gfx: transition_f uTex is not sampler index 0 (category %u index %u)",
                     (unsigned int)sceGxmProgramParameterGetCategory(u_tex_trans),
                     (unsigned int)sceGxmProgramParameterGetResourceIndex(u_tex_trans));
        goto fail;
    }
    const SceGxmProgramParameter *u_tex2_trans =
        sceGxmProgramFindParameterByName(shaders->transition_f, "uTex2");
    if (!u_tex2_trans) {
        v2d__gfx_log("gfx: transition_f has no uTex2 sampler");
        goto fail;
    }
    if (sceGxmProgramParameterGetCategory(u_tex2_trans) != SCE_GXM_PARAMETER_CATEGORY_SAMPLER ||
        sceGxmProgramParameterGetResourceIndex(u_tex2_trans) != 1u) {
        v2d__gfx_log("gfx: transition_f uTex2 is not sampler index 1 (category %u index %u)",
                     (unsigned int)sceGxmProgramParameterGetCategory(u_tex2_trans),
                     (unsigned int)sceGxmProgramParameterGetResourceIndex(u_tex2_trans));
        goto fail;
    }
    const SceGxmProgramParameter *u_transition =
        find_default_uniform(shaders->transition_f, "uTransition");
    if (!u_transition) goto fail;
    const SceGxmProgramParameter *u_tex_size_trans =
        find_default_uniform(shaders->transition_f, "uTexSize");
    if (!u_tex_size_trans) goto fail;

    for (unsigned int blend = 0; blend < V2D_BLEND_COUNT; blend++) {
        const SceGxmBlendInfo *bi = k_blend_infos[blend];
        e = sceGxmShaderPatcherCreateFragmentProgram(patcher, s_ids[7],
                                                     SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                     SCE_GXM_MULTISAMPLE_NONE, bi,
                                                     shaders->quad_v,
                                                     &s_programs[V2D_PROG_TRANSITION][blend].fp);
        if (e < 0) {
            v2d__gfx_log("gfx: transition CreateFragmentProgram (blend %u) failed 0x%08X",
                         blend, (unsigned int)e);
            goto fail;
        }
        s_programs[V2D_PROG_TRANSITION][blend].vp = s_quad_vp;
        s_programs[V2D_PROG_TRANSITION][blend].u_screen = u_screen;
        s_programs[V2D_PROG_TRANSITION][blend].u_tex = u_tex_trans;
        s_programs[V2D_PROG_TRANSITION][blend].u_tex2 = u_tex2_trans;
        s_programs[V2D_PROG_TRANSITION][blend].u_transition = u_transition;
        s_programs[V2D_PROG_TRANSITION][blend].u_tex_size = u_tex_size_trans;
    }

    const SceGxmProgramParameter *u_tex_grade =
        sceGxmProgramFindParameterByName(shaders->grade_f, "uTex");
    if (!u_tex_grade) {
        v2d__gfx_log("gfx: grade_f has no uTex sampler");
        goto fail;
    }
    if (sceGxmProgramParameterGetCategory(u_tex_grade) != SCE_GXM_PARAMETER_CATEGORY_SAMPLER ||
        sceGxmProgramParameterGetResourceIndex(u_tex_grade) != 0u) {
        v2d__gfx_log("gfx: grade_f uTex is not sampler index 0 (category %u index %u)",
                     (unsigned int)sceGxmProgramParameterGetCategory(u_tex_grade),
                     (unsigned int)sceGxmProgramParameterGetResourceIndex(u_tex_grade));
        goto fail;
    }
    const SceGxmProgramParameter *u_grade =
        find_default_uniform(shaders->grade_f, "uGrade");
    if (!u_grade) goto fail;

    for (unsigned int blend = 0; blend < V2D_BLEND_COUNT; blend++) {
        const SceGxmBlendInfo *bi = k_blend_infos[blend];
        e = sceGxmShaderPatcherCreateFragmentProgram(patcher, s_ids[8],
                                                     SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                     SCE_GXM_MULTISAMPLE_NONE, bi,
                                                     shaders->quad_v,
                                                     &s_programs[V2D_PROG_GRADE][blend].fp);
        if (e < 0) {
            v2d__gfx_log("gfx: grade CreateFragmentProgram (blend %u) failed 0x%08X",
                         blend, (unsigned int)e);
            goto fail;
        }
        s_programs[V2D_PROG_GRADE][blend].vp = s_quad_vp;
        s_programs[V2D_PROG_GRADE][blend].u_screen = u_screen;
        s_programs[V2D_PROG_GRADE][blend].u_tex = u_tex_grade;
        s_programs[V2D_PROG_GRADE][blend].u_grade = u_grade;
    }

    s_ready = 1;
    return 0;

fail:
    v2d__gfx_programs_shutdown(patcher);
    return -1;
}

void v2d__gfx_programs_shutdown(SceGxmShaderPatcher *patcher)
{
    if (!patcher) patcher = s_patcher;
    v2d__gfx_custom_shutdown();

    for (unsigned int p = 0; p < V2D_PROG_COUNT; p++) {
        for (unsigned int b = 0; b < V2D_BLEND_COUNT; b++) {
            if (s_programs[p][b].fp) {
                sceGxmShaderPatcherReleaseFragmentProgram(patcher, s_programs[p][b].fp);
            }
        }
    }
    if (s_clear_vp) sceGxmShaderPatcherReleaseVertexProgram(patcher, s_clear_vp);
    if (s_quad_vp) sceGxmShaderPatcherReleaseVertexProgram(patcher, s_quad_vp);

    for (unsigned int i = 0; i < sizeof(s_ids) / sizeof(s_ids[0]); i++) {
        if (s_ids[i]) sceGxmShaderPatcherUnregisterProgram(patcher, s_ids[i]);
    }

    memset(s_ids, 0, sizeof(s_ids));
    memset(s_programs, 0, sizeof(s_programs));
    s_clear_vp = NULL;
    s_quad_vp = NULL;
    s_quad_v_prog = NULL;
    s_patcher = NULL;
    s_ready = 0;
}

const V2dGfxProgram *v2d__gfx_program_get(uint8_t program, uint8_t blend)
{
    if (!s_ready) return NULL;
    if (program >= V2D_PROG_COUNT || blend >= V2D_BLEND_COUNT) return NULL;
    const V2dGfxProgram *p = &s_programs[program][blend];
    if (!p->vp || !p->fp) return NULL;
    return p;
}


/* ---- S25 custom 2D shaders ------------------------------------------------- */

#define V2D_GFX_CUSTOM_MAX 16
#define V2D_GFX_CUSTOM_UNIFORMS 16
#define V2D_GFX_CUSTOM_MAX_FLOATS 16
#define V2D_GFX_CUSTOM_BLOB_MAX (64u * 1024u)

typedef struct V2dGfxCustomUniform {
    const SceGxmProgramParameter *vp_param;
    const SceGxmProgramParameter *fp_param;
    int components;
    int array_size;
    int is_sampler;
    int sampler_unit;
    int stage_mask;
} V2dGfxCustomUniform;

typedef struct V2dGfxCustom {
    int active;
    int pending;
    uint32_t retire_tag;
    SceGxmShaderPatcherId vs_id;
    SceGxmShaderPatcherId fs_id;
    void *vs_blob;
    void *fs_blob;
    unsigned int vs_size;
    unsigned int fs_size;
    const SceGxmProgram *vs_prog;
    const SceGxmProgram *fs_prog;
    int custom_vs;
    SceGxmVertexProgram *vp;
    V2dGfxProgram prog[V2D_BLEND_COUNT];
    const SceGxmProgramParameter *u_screen;
    int has_primary_sampler;
    int has_secondary_sampler;
    int uniform_count;
    V2dGfxCustomUniform uniforms[V2D_GFX_CUSTOM_UNIFORMS];
} V2dGfxCustom;

static V2dGfxCustom s_custom[V2D_GFX_CUSTOM_MAX];
static V2dGfxCustom s_custom_pending[V2D_GFX_CUSTOM_MAX];

static void *gfx_alloc_blob(unsigned int size, size_t align)
{
    if (size == 0u || size > V2D_GFX_CUSTOM_BLOB_MAX) return NULL;
    void *raw = malloc((size_t)size + align + sizeof(void *));
    if (!raw) return NULL;
    uintptr_t p = ((uintptr_t)raw + sizeof(void *) + align - 1u) & ~(uintptr_t)(align - 1u);
    ((void **)p)[-1] = raw;
    return (void *)p;
}

static void gfx_free_blob(void *ptr)
{
    if (ptr) free(((void **)ptr)[-1]);
}

static void custom_release_struct(V2dGfxCustom *c)
{
    if (!c || !s_patcher) return;
    for (unsigned int b = 0; b < V2D_BLEND_COUNT; b++) {
        if (c->prog[b].fp) {
            sceGxmShaderPatcherReleaseFragmentProgram(s_patcher, c->prog[b].fp);
            c->prog[b].fp = NULL;
        }
    }
    if (c->vp && c->custom_vs) {
        sceGxmShaderPatcherReleaseVertexProgram(s_patcher, c->vp);
        c->vp = NULL;
    }
    if (c->vs_id) sceGxmShaderPatcherUnregisterProgram(s_patcher, c->vs_id);
    if (c->fs_id) sceGxmShaderPatcherUnregisterProgram(s_patcher, c->fs_id);
    c->vs_id = NULL;
    c->fs_id = NULL;
    gfx_free_blob(c->vs_blob);
    gfx_free_blob(c->fs_blob);
    c->vs_blob = NULL;
    c->fs_blob = NULL;
    c->active = 0;
    c->pending = 0;
}

static void v2d__gfx_custom_reset_table(void)
{
    memset(s_custom, 0, sizeof(s_custom));
    memset(s_custom_pending, 0, sizeof(s_custom_pending));
}

static int find_sampler(const SceGxmProgram *prog, const char *a, const char *b, unsigned int unit)
{
    const char *name = NULL;
    if (a && sceGxmProgramFindParameterByName(prog, a)) name = a;
    else if (b && sceGxmProgramFindParameterByName(prog, b)) name = b;
    if (!name) return 0;
    const SceGxmProgramParameter *p = sceGxmProgramFindParameterByName(prog, name);
    if (!p) return 0;
    if (sceGxmProgramParameterGetCategory(p) != SCE_GXM_PARAMETER_CATEGORY_SAMPLER) {
        v2d__gfx_log("gfx: custom sampler '%s' is not a sampler", name);
        return -1;
    }
    if (sceGxmProgramParameterGetResourceIndex(p) != unit) {
        v2d__gfx_log("gfx: custom sampler '%s' resource %u, expected %u", name,
                     sceGxmProgramParameterGetResourceIndex(p), unit);
        return -1;
    }
    return 1;
}

int v2d__gfx_custom_create(uint32_t slot, const unsigned char *vs, unsigned int vs_size,
                           const unsigned char *fs, unsigned int fs_size)
{
    if (!s_ready || !s_patcher || slot >= V2D_GFX_CUSTOM_MAX || !fs || fs_size == 0u) return -1;
    V2dGfxCustom *c = &s_custom[slot];
    if (c->active) return -1;
    memset(c, 0, sizeof(*c));

    c->fs_blob = gfx_alloc_blob(fs_size, 16u);
    if (!c->fs_blob) return -1;
    memcpy(c->fs_blob, fs, fs_size);
    c->fs_size = fs_size;
    c->fs_prog = (const SceGxmProgram *)c->fs_blob;
    c->prog[0].vp = NULL;

    if (vs && vs_size > 0u) {
        c->vs_blob = gfx_alloc_blob(vs_size, 16u);
        if (!c->vs_blob) goto fail;
        memcpy(c->vs_blob, vs, vs_size);
        c->vs_size = vs_size;
        c->vs_prog = (const SceGxmProgram *)c->vs_blob;
        c->custom_vs = 1;
        if (register_program(s_patcher, c->vs_prog, &c->vs_id) < 0) goto fail;
        SceGxmVertexAttribute attrs[3];
        unsigned int attr_count = 0;
        for (unsigned int i = 0; i < sizeof(k_quad_attrs) / sizeof(k_quad_attrs[0]); i++) {
            const V2dQuadAttrDesc *d = &k_quad_attrs[i];
            const SceGxmProgramParameter *p =
                sceGxmProgramFindParameterByName(c->vs_prog, d->name);
            if (!p) {
                if (d->required) {
                    v2d__gfx_log("gfx: custom vertex program has no %s attribute", d->name);
                    goto fail;
                }
                continue;
            }
            SceGxmVertexAttribute *a = &attrs[attr_count++];
            memset(a, 0, sizeof(*a));
            a->streamIndex = 0;
            a->offset = d->offset;
            a->format = d->format;
            a->componentCount = d->components;
            a->regIndex = (uint16_t)sceGxmProgramParameterGetResourceIndex(p);
        }
        SceGxmVertexStream stream;
        stream.stride = 12;
        stream.indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;
        if (sceGxmShaderPatcherCreateVertexProgram(s_patcher, c->vs_id, attrs, attr_count,
                                                    &stream, 1, &c->vp) < 0) {
            v2d__gfx_log("gfx: custom vertex program creation failed");
            goto fail;
        }
        c->u_screen = find_default_uniform(c->vs_prog, "uScreen");
        if (!c->u_screen) goto fail;
    } else {
        c->vs_prog = s_quad_v_prog;
        c->vp = s_quad_vp;
        c->u_screen = s_quad_v_prog ? find_default_uniform(s_quad_v_prog, "uScreen") : NULL;
        if (!c->u_screen) goto fail;
    }

    if (register_program(s_patcher, c->fs_prog, &c->fs_id) < 0) goto fail;
    int prim = find_sampler(c->fs_prog, "uTex", "texture0", 0u);
    if (prim < 0) goto fail;
    c->has_primary_sampler = prim;
    int sec = find_sampler(c->fs_prog, "uTex2", "texture1", 1u);
    if (sec < 0) goto fail;
    c->has_secondary_sampler = sec;

    for (unsigned int b = 0; b < V2D_BLEND_COUNT; b++) {
        c->prog[b].vp = c->vp;
        c->prog[b].fp = NULL;
        c->prog[b].u_screen = c->u_screen;
    }
    c->active = 1;
    return 0;

fail:
    custom_release_struct(c);
    return -1;
}

static const V2dGfxProgram *custom_get_program(uint32_t slot, uint8_t blend)
{
    if (slot >= V2D_GFX_CUSTOM_MAX || blend >= V2D_BLEND_COUNT) return NULL;
    V2dGfxCustom *c = &s_custom[slot];
    if (!c->active || !c->fs_id || !c->fs_prog) return NULL;
    if (!c->prog[blend].fp) {
        const SceGxmBlendInfo *bi = k_blend_infos[blend];
        SceGxmFragmentProgram *fp = NULL;
        int e = sceGxmShaderPatcherCreateFragmentProgram(s_patcher, c->fs_id,
                                                         SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
                                                         SCE_GXM_MULTISAMPLE_NONE, bi,
                                                         c->vs_prog, &fp);
        if (e < 0 || !fp) {
            v2d__gfx_log("gfx: custom fragment program creation failed (blend %u) 0x%08X",
                         (unsigned int)blend, (unsigned int)e);
            return NULL;
        }
        c->prog[blend].fp = fp;
        c->prog[blend].vp = c->vp;
    }
    return &c->prog[blend];
}

static int custom_find_uniform(uint32_t slot, const char *name, int want_stage,
                               int *components, int *array_size, int *is_sampler,
                               int *sampler_unit, int *stage_mask,
                               const SceGxmProgramParameter **vp_out,
                               const SceGxmProgramParameter **fp_out)
{
    if (slot >= V2D_GFX_CUSTOM_MAX || !name || name[0] == '\0') return -1;
    V2dGfxCustom *c = &s_custom[slot];
    if (!c->active) return -1;

    int found = 0;
    const SceGxmProgramParameter *vp_param = NULL;
    const SceGxmProgramParameter *fp_param = NULL;
    int comps = 0, arr = 1, samp = 0, unit = 0, stage = 0;

    if ((want_stage == 0 || (want_stage & 2)) && c->fs_prog) {
        const SceGxmProgramParameter *p = sceGxmProgramFindParameterByName(c->fs_prog, name);
        if (p) {
            SceGxmParameterCategory cat = sceGxmProgramParameterGetCategory(p);
            if (cat == SCE_GXM_PARAMETER_CATEGORY_SAMPLER) {
                unsigned int r = sceGxmProgramParameterGetResourceIndex(p);
                if (r <= 1u) {
                    samp = 1;
                    unit = (int)r;
                    comps = 1;
                    arr = 1;
                    stage |= 2;
                    found = 1;
                }
            } else if (cat == SCE_GXM_PARAMETER_CATEGORY_UNIFORM &&
                       sceGxmProgramParameterGetContainerIndex(p) == 14u) {
                comps = (int)sceGxmProgramParameterGetComponentCount(p);
                arr = (int)sceGxmProgramParameterGetArraySize(p);
                if (arr < 1) arr = 1;
                fp_param = p;
                stage |= 2;
                found = 1;
            }
        }
    }
    if ((want_stage == 0 || (want_stage & 1)) && c->vs_prog) {
        const SceGxmProgramParameter *p = sceGxmProgramFindParameterByName(c->vs_prog, name);
        if (p) {
            SceGxmParameterCategory cat = sceGxmProgramParameterGetCategory(p);
            if (cat == SCE_GXM_PARAMETER_CATEGORY_UNIFORM &&
                sceGxmProgramParameterGetContainerIndex(p) == 14u) {
                if (!found) {
                    comps = (int)sceGxmProgramParameterGetComponentCount(p);
                    arr = (int)sceGxmProgramParameterGetArraySize(p);
                    if (arr < 1) arr = 1;
                }
                vp_param = p;
                stage |= 1;
                found = 1;
            }
        }
    }
    if (!found) return -1;
    if (components) *components = comps;
    if (array_size) *array_size = arr;
    if (is_sampler) *is_sampler = samp;
    if (sampler_unit) *sampler_unit = unit;
    if (stage_mask) *stage_mask = stage;
    if (vp_out) *vp_out = vp_param;
    if (fp_out) *fp_out = fp_param;
    return 0;
}

int v2d__gfx_custom_uniform_info(uint32_t slot, const char *name, int *components,
                                 int *array_size, int *is_sampler, int *sampler_unit,
                                 int *stage_mask)
{
    return custom_find_uniform(slot, name, 0, components, array_size, is_sampler,
                               sampler_unit, stage_mask, NULL, NULL);
}

int v2d__gfx_custom_bind_uniform(uint32_t slot, uint32_t loc, const char *name)
{
    if (slot >= V2D_GFX_CUSTOM_MAX || loc >= V2D_GFX_CUSTOM_UNIFORMS) return -1;
    int comps = 0, arr = 1, samp = 0, unit = 0, stage = 0;
    const SceGxmProgramParameter *vp_param = NULL;
    const SceGxmProgramParameter *fp_param = NULL;
    if (custom_find_uniform(slot, name, 0, &comps, &arr, &samp, &unit, &stage,
                            &vp_param, &fp_param) < 0) {
        return -1;
    }
    if (!samp && comps * arr > V2D_GFX_CUSTOM_MAX_FLOATS) return -1;
    V2dGfxCustom *c = &s_custom[slot];
    V2dGfxCustomUniform *u = &c->uniforms[loc];
    u->vp_param = vp_param;
    u->fp_param = fp_param;
    u->components = comps;
    u->array_size = arr;
    u->is_sampler = samp;
    u->sampler_unit = unit;
    u->stage_mask = stage;
    if ((int)loc + 1 > c->uniform_count) c->uniform_count = (int)loc + 1;
    return 0;
}

void v2d__gfx_custom_destroy(uint32_t slot, uint32_t retire_tag)
{
    if (slot >= V2D_GFX_CUSTOM_MAX) return;
    V2dGfxCustom *c = &s_custom[slot];
    if (!c->active) return;
    for (int i = 0; i < V2D_GFX_CUSTOM_MAX; i++) {
        if (!s_custom_pending[i].pending) {
            s_custom_pending[i] = *c;
            s_custom_pending[i].pending = 1;
            s_custom_pending[i].retire_tag = retire_tag;
            memset(c, 0, sizeof(*c));
            return;
        }
    }
    v2d__gfx_log("gfx: custom shader retire queue full, releasing immediately");
    custom_release_struct(c);
}

void v2d__gfx_custom_retire(uint32_t completed_tag)
{
    for (int i = 0; i < V2D_GFX_CUSTOM_MAX; i++) {
        V2dGfxCustom *c = &s_custom_pending[i];
        if (!c->pending) continue;
        if (completed_tag == 0xFFFFFFFFu || c->retire_tag <= completed_tag) {
            custom_release_struct(c);
        }
    }
}

void v2d__gfx_custom_shutdown(void)
{
    for (int i = 0; i < V2D_GFX_CUSTOM_MAX; i++) {
        if (s_custom[i].active) custom_release_struct(&s_custom[i]);
        if (s_custom_pending[i].pending) custom_release_struct(&s_custom_pending[i]);
        memset(&s_custom[i], 0, sizeof(s_custom[i]));
        memset(&s_custom_pending[i], 0, sizeof(s_custom_pending[i]));
    }
}

const V2dGfxProgram *v2d__gfx_custom_program_get(uint32_t slot, uint8_t blend)
{
    return custom_get_program(slot, blend);
}

void v2d__gfx_custom_sampler_flags(uint32_t slot, int *primary, int *secondary)
{
    if (primary) *primary = 0;
    if (secondary) *secondary = 0;
    if (slot >= V2D_GFX_CUSTOM_MAX) return;
    V2dGfxCustom *c = &s_custom[slot];
    if (!c->active) return;
    if (primary) *primary = c->has_primary_sampler;
    if (secondary) *secondary = c->has_secondary_sampler;
}

int v2d__gfx_custom_submit(SceGxmContext *ctx, V2dGfxState *st, const V2dDrawCmd *c,
                           const float u_screen[4], const void *stream, const void *index_data,
                           uint32_t index_count, uint32_t vertices, const float *uniform_base,
                           const V2dGfxTexture *t, const V2dGfxTexture *t2, V2dGfxStats *stats)
{
    if (!ctx || !st || !c || c->reserved >= V2D_GFX_CUSTOM_MAX) return -1;
    V2dGfxCustom *cs = &s_custom[c->reserved];
    if (!cs->active) return -1;
    const V2dGfxProgram *p = custom_get_program(c->reserved, c->blend);
    if (!p || !p->vp || !p->fp) return -1;
    if (v2d__gfx_state_set_program(st, ctx, p) < 0) return -1;

    void *vub = NULL;
    if (sceGxmReserveVertexDefaultUniformBuffer(ctx, &vub) >= 0 && vub && cs->u_screen) {
        sceGxmSetUniformDataF(vub, cs->u_screen, 0, 4, u_screen);
    }
    void *fub = NULL;

    unsigned int off = 0u;
    unsigned int total = c->u.custom.uniform_count;
    for (int loc = 0; loc < cs->uniform_count; loc++) {
        const V2dGfxCustomUniform *u = &cs->uniforms[loc];
        if (u->is_sampler) continue;
        unsigned int count = (unsigned int)(u->components * u->array_size);
        unsigned int align4 = (count + 3u) & ~3u;
        if (!uniform_base || off + align4 > total) return -1;
        const float *values = uniform_base + off;
        off += align4;
        if (u->vp_param) {
            if (!vub) {
                if (sceGxmReserveVertexDefaultUniformBuffer(ctx, &vub) < 0 || !vub) return -1;
            }
            sceGxmSetUniformDataF(vub, u->vp_param, 0, count, values);
        }
        if (u->fp_param) {
            if (!fub) {
                if (sceGxmReserveFragmentDefaultUniformBuffer(ctx, &fub) < 0 || !fub) return -1;
            }
            sceGxmSetUniformDataF(fub, u->fp_param, 0, count, values);
        }
    }
    (void)t;
    (void)t2;
    if (v2d__gfx_state_set_stream(st, ctx, stream) < 0) return -1;
    int e = sceGxmDraw(ctx, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16,
                       index_data, index_count);
    if (e >= 0 && stats) {
        stats->draw_calls++;
        stats->vertices += vertices;
    }
    return e >= 0 ? 0 : e;
}
