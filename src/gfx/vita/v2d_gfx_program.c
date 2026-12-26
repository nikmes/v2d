#include "v2d_gfx.h"

#include <string.h>

static SceGxmShaderPatcher *s_patcher;
static SceGxmShaderPatcherId s_ids[9]; /* quad_v, solid_f, clear_v, clear_f, rgba_f, mask_f, effect_f, transition_f, grade_f */
static V2dGfxProgram s_programs[V2D_PROG_COUNT][V2D_BLEND_COUNT];
static SceGxmVertexProgram *s_clear_vp;
static SceGxmVertexProgram *s_quad_vp;
static int s_ready;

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
    s_clear_vp = NULL;
    s_quad_vp = NULL;
    s_patcher = patcher;

    if (!shaders->quad_v || !shaders->solid_f || !shaders->clear_v || !shaders->clear_f ||
        !shaders->rgba_f || !shaders->mask_f || !shaders->effect_f ||
        !shaders->transition_f || !shaders->grade_f) {
        v2d__gfx_log("gfx: incomplete shader set");
        return -1;
    }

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
