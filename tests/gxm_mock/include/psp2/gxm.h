#ifndef V2D_GXM_MOCK_H
#define V2D_GXM_MOCK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SceGxmContext SceGxmContext;
typedef struct SceGxmRenderTarget SceGxmRenderTarget;
typedef struct SceGxmSyncObject SceGxmSyncObject;
typedef struct SceGxmValidRegion SceGxmValidRegion;
typedef struct SceGxmColorSurface { int words[12]; } SceGxmColorSurface;
typedef struct SceGxmDepthStencilSurface { int words[5]; } SceGxmDepthStencilSurface;
typedef struct SceGxmNotification {
    volatile unsigned int *address;
    unsigned int value;
} SceGxmNotification;
typedef struct SceGxmRenderTargetParams {
    uint32_t flags;
    uint16_t width;
    uint16_t height;
    uint16_t scenesPerFrame;
    uint16_t multisampleMode;
    uint32_t multisampleLocations;
    int driverMemBlock;
} SceGxmRenderTargetParams;
typedef struct SceGxmShaderPatcher SceGxmShaderPatcher;
typedef struct SceGxmRegisteredProgram SceGxmRegisteredProgram;
typedef SceGxmRegisteredProgram *SceGxmShaderPatcherId;
typedef struct SceGxmProgram SceGxmProgram;
typedef enum SceGxmParameterCategory {
    SCE_GXM_PARAMETER_CATEGORY_ATTRIBUTE = 0,
    SCE_GXM_PARAMETER_CATEGORY_UNIFORM = 1,
    SCE_GXM_PARAMETER_CATEGORY_SAMPLER = 2,
    SCE_GXM_PARAMETER_CATEGORY_UNIFORM_BUFFER = 4
} SceGxmParameterCategory;

typedef struct SceGxmProgramParameter {
    const char *name;
    unsigned int resource;
    unsigned int container;
    unsigned int category;
    unsigned int components;
    unsigned int array_size;
    unsigned int type;
} SceGxmProgramParameter;
typedef struct SceGxmVertexProgram SceGxmVertexProgram;
typedef struct SceGxmFragmentProgram SceGxmFragmentProgram;
typedef struct SceGxmTexture { uint32_t words[4]; } SceGxmTexture;

typedef enum SceGxmTextureFormat {
    SCE_GXM_TEXTURE_FORMAT_U8_000R = 0x00001000u,
    SCE_GXM_TEXTURE_FORMAT_U8_111R = 0x00002000u,
    SCE_GXM_TEXTURE_FORMAT_U8_R000 = 0x00006000u,
    SCE_GXM_TEXTURE_FORMAT_U8_R111 = 0x00007000u,
    SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR = 0x0C000000u
} SceGxmTextureFormat;

typedef enum SceGxmTextureFilter {
    SCE_GXM_TEXTURE_FILTER_POINT = 0x00000000u,
    SCE_GXM_TEXTURE_FILTER_LINEAR = 0x00000001u,
    SCE_GXM_TEXTURE_FILTER_MIPMAP_LINEAR = 0x00000002u,
    SCE_GXM_TEXTURE_FILTER_MIPMAP_POINT = 0x00000003u
} SceGxmTextureFilter;

typedef enum SceGxmTextureMipFilter {
    SCE_GXM_TEXTURE_MIP_FILTER_DISABLED = 0x00000000u,
    SCE_GXM_TEXTURE_MIP_FILTER_ENABLED = 0x00000200u
} SceGxmTextureMipFilter;

typedef enum SceGxmTextureAddrMode {
    SCE_GXM_TEXTURE_ADDR_REPEAT = 0x00000000u,
    SCE_GXM_TEXTURE_ADDR_MIRROR = 0x00000001u,
    SCE_GXM_TEXTURE_ADDR_CLAMP = 0x00000002u,
    SCE_GXM_TEXTURE_ADDR_MIRROR_CLAMP = 0x00000003u
} SceGxmTextureAddrMode;

typedef enum SceGxmProgramType {
    SCE_GXM_VERTEX_PROGRAM = 0,
    SCE_GXM_FRAGMENT_PROGRAM = 1
} SceGxmProgramType;

typedef enum SceGxmAttributeFormat {
    SCE_GXM_ATTRIBUTE_FORMAT_U8 = 0,
    SCE_GXM_ATTRIBUTE_FORMAT_S8,
    SCE_GXM_ATTRIBUTE_FORMAT_U16,
    SCE_GXM_ATTRIBUTE_FORMAT_S16,
    SCE_GXM_ATTRIBUTE_FORMAT_U8N,
    SCE_GXM_ATTRIBUTE_FORMAT_S8N,
    SCE_GXM_ATTRIBUTE_FORMAT_U16N,
    SCE_GXM_ATTRIBUTE_FORMAT_S16N,
    SCE_GXM_ATTRIBUTE_FORMAT_F16,
    SCE_GXM_ATTRIBUTE_FORMAT_F32,
    SCE_GXM_ATTRIBUTE_FORMAT_UNTYPED
} SceGxmAttributeFormat;

typedef enum SceGxmOutputRegisterFormat {
    SCE_GXM_OUTPUT_REGISTER_FORMAT_DECLARED = 0,
    SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
    SCE_GXM_OUTPUT_REGISTER_FORMAT_CHAR4,
    SCE_GXM_OUTPUT_REGISTER_FORMAT_USHORT2,
    SCE_GXM_OUTPUT_REGISTER_FORMAT_SHORT2,
    SCE_GXM_OUTPUT_REGISTER_FORMAT_HALF4,
    SCE_GXM_OUTPUT_REGISTER_FORMAT_HALF2,
    SCE_GXM_OUTPUT_REGISTER_FORMAT_FLOAT2,
    SCE_GXM_OUTPUT_REGISTER_FORMAT_FLOAT
} SceGxmOutputRegisterFormat;

typedef enum SceGxmColorFormat {
    SCE_GXM_COLOR_FORMAT_A8B8G8R8 = 0x12100000u
} SceGxmColorFormat;

typedef enum SceGxmColorSurfaceType {
    SCE_GXM_COLOR_SURFACE_LINEAR = 0x00000000u,
    SCE_GXM_COLOR_SURFACE_TILED = 0x04000000u,
    SCE_GXM_COLOR_SURFACE_SWIZZLED = 0x08000000u
} SceGxmColorSurfaceType;

typedef enum SceGxmColorSurfaceScaleMode {
    SCE_GXM_COLOR_SURFACE_SCALE_NONE = 0x00000000u
} SceGxmColorSurfaceScaleMode;

typedef enum SceGxmOutputRegisterSize {
    SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT = 0x00000000u
} SceGxmOutputRegisterSize;

typedef enum SceGxmDepthStencilFormat {
    SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24 = 0x01266000u
} SceGxmDepthStencilFormat;

typedef enum SceGxmDepthStencilSurfaceType {
    SCE_GXM_DEPTH_STENCIL_SURFACE_LINEAR = 0x00000000u,
    SCE_GXM_DEPTH_STENCIL_SURFACE_TILED = 0x00011000u
} SceGxmDepthStencilSurfaceType;

typedef enum SceGxmMultisampleMode {
    SCE_GXM_MULTISAMPLE_NONE = 0,
    SCE_GXM_MULTISAMPLE_2X,
    SCE_GXM_MULTISAMPLE_4X
} SceGxmMultisampleMode;

typedef enum SceGxmIndexFormat {
    SCE_GXM_INDEX_FORMAT_U16 = 0x00000000u,
    SCE_GXM_INDEX_FORMAT_U32 = 0x01000000u
} SceGxmIndexFormat;

typedef enum SceGxmPrimitiveType {
    SCE_GXM_PRIMITIVE_TRIANGLES = 0x00000000u,
    SCE_GXM_PRIMITIVE_LINES = 0x04000000u,
    SCE_GXM_PRIMITIVE_POINTS = 0x08000000u,
    SCE_GXM_PRIMITIVE_TRIANGLE_STRIP = 0x0C000000u,
    SCE_GXM_PRIMITIVE_TRIANGLE_FAN = 0x10000000u,
    SCE_GXM_PRIMITIVE_TRIANGLE_EDGES = 0x14000000u
} SceGxmPrimitiveType;

typedef enum SceGxmIndexSource {
    SCE_GXM_INDEX_SOURCE_INDEX_16BIT = 0,
    SCE_GXM_INDEX_SOURCE_INDEX_32BIT = 1,
    SCE_GXM_INDEX_SOURCE_INSTANCE_16BIT = 2,
    SCE_GXM_INDEX_SOURCE_INSTANCE_32BIT = 3
} SceGxmIndexSource;

typedef enum SceGxmBlendFunc {
    SCE_GXM_BLEND_FUNC_NONE = 0,
    SCE_GXM_BLEND_FUNC_ADD,
    SCE_GXM_BLEND_FUNC_SUBTRACT,
    SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT,
    SCE_GXM_BLEND_FUNC_MIN,
    SCE_GXM_BLEND_FUNC_MAX
} SceGxmBlendFunc;

typedef enum SceGxmBlendFactor {
    SCE_GXM_BLEND_FACTOR_ZERO = 0,
    SCE_GXM_BLEND_FACTOR_ONE,
    SCE_GXM_BLEND_FACTOR_SRC_COLOR,
    SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_COLOR,
    SCE_GXM_BLEND_FACTOR_SRC_ALPHA,
    SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
    SCE_GXM_BLEND_FACTOR_DST_COLOR,
    SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_COLOR,
    SCE_GXM_BLEND_FACTOR_DST_ALPHA,
    SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_ALPHA,
    SCE_GXM_BLEND_FACTOR_SRC_ALPHA_SATURATE,
    SCE_GXM_BLEND_FACTOR_DST_ALPHA_SATURATE
} SceGxmBlendFactor;

typedef enum SceGxmColorMask {
    SCE_GXM_COLOR_MASK_NONE = 0,
    SCE_GXM_COLOR_MASK_A = (1 << 0),
    SCE_GXM_COLOR_MASK_R = (1 << 1),
    SCE_GXM_COLOR_MASK_G = (1 << 2),
    SCE_GXM_COLOR_MASK_B = (1 << 3),
    SCE_GXM_COLOR_MASK_ALL = (SCE_GXM_COLOR_MASK_A | SCE_GXM_COLOR_MASK_B |
                              SCE_GXM_COLOR_MASK_G | SCE_GXM_COLOR_MASK_R)
} SceGxmColorMask;

typedef enum SceGxmViewportMode {
    SCE_GXM_VIEWPORT_DISABLED = 0x00010000u,
    SCE_GXM_VIEWPORT_ENABLED = 0x00000000u
} SceGxmViewportMode;

typedef enum SceGxmCullMode {
    SCE_GXM_CULL_NONE = 0x00000000u,
    SCE_GXM_CULL_CW = 0x00000001u,
    SCE_GXM_CULL_CCW = 0x00000002u
} SceGxmCullMode;

typedef enum SceGxmTwoSidedMode {
    SCE_GXM_TWO_SIDED_DISABLED = 0x00000000u,
    SCE_GXM_TWO_SIDED_ENABLED = 0x00000800u
} SceGxmTwoSidedMode;

typedef enum SceGxmDepthWriteMode {
    SCE_GXM_DEPTH_WRITE_DISABLED = 0x00100000u,
    SCE_GXM_DEPTH_WRITE_ENABLED = 0x00000000u
} SceGxmDepthWriteMode;

typedef enum SceGxmDepthFunc {
    SCE_GXM_DEPTH_FUNC_NEVER = 0x00000000u,
    SCE_GXM_DEPTH_FUNC_LESS = 0x00400000u,
    SCE_GXM_DEPTH_FUNC_EQUAL = 0x00800000u,
    SCE_GXM_DEPTH_FUNC_LESS_EQUAL = 0x00C00000u,
    SCE_GXM_DEPTH_FUNC_GREATER = 0x01000000u,
    SCE_GXM_DEPTH_FUNC_NOT_EQUAL = 0x01400000u,
    SCE_GXM_DEPTH_FUNC_GREATER_EQUAL = 0x01800000u,
    SCE_GXM_DEPTH_FUNC_ALWAYS = 0x01C00000u
} SceGxmDepthFunc;

typedef enum SceGxmStencilFunc {
    SCE_GXM_STENCIL_FUNC_NEVER = 0x00000000u,
    SCE_GXM_STENCIL_FUNC_LESS = 0x02000000u,
    SCE_GXM_STENCIL_FUNC_EQUAL = 0x04000000u,
    SCE_GXM_STENCIL_FUNC_LESS_EQUAL = 0x06000000u,
    SCE_GXM_STENCIL_FUNC_GREATER = 0x08000000u,
    SCE_GXM_STENCIL_FUNC_NOT_EQUAL = 0x0A000000u,
    SCE_GXM_STENCIL_FUNC_GREATER_EQUAL = 0x0C000000u,
    SCE_GXM_STENCIL_FUNC_ALWAYS = 0x0E000000u
} SceGxmStencilFunc;

typedef enum SceGxmStencilOp {
    SCE_GXM_STENCIL_OP_KEEP = 0x00000000u,
    SCE_GXM_STENCIL_OP_ZERO = 0x00000001u,
    SCE_GXM_STENCIL_OP_REPLACE = 0x00000002u,
    SCE_GXM_STENCIL_OP_INCR = 0x00000003u,
    SCE_GXM_STENCIL_OP_DECR = 0x00000004u,
    SCE_GXM_STENCIL_OP_INVERT = 0x00000005u,
    SCE_GXM_STENCIL_OP_INCR_WRAP = 0x00000006u,
    SCE_GXM_STENCIL_OP_DECR_WRAP = 0x00000007u
} SceGxmStencilOp;

typedef struct SceGxmVertexAttribute {
    uint16_t streamIndex;
    uint16_t offset;
    uint8_t format;
    uint8_t componentCount;
    uint16_t regIndex;
} SceGxmVertexAttribute;

typedef struct SceGxmVertexStream {
    uint16_t stride;
    uint16_t indexSource;
} SceGxmVertexStream;

typedef struct SceGxmBlendInfo {
    uint8_t colorMask;
    uint8_t colorFunc : 4;
    uint8_t alphaFunc : 4;
    uint8_t colorSrc : 4;
    uint8_t colorDst : 4;
    uint8_t alphaSrc : 4;
    uint8_t alphaDst : 4;
} SceGxmBlendInfo;

int sceGxmProgramCheck(const SceGxmProgram *program);
const SceGxmProgramParameter *sceGxmProgramFindParameterByName(const SceGxmProgram *program,
                                                              const char *name);
unsigned int sceGxmProgramParameterGetResourceIndex(const SceGxmProgramParameter *parameter);
unsigned int sceGxmProgramParameterGetContainerIndex(const SceGxmProgramParameter *parameter);
SceGxmParameterCategory sceGxmProgramParameterGetCategory(const SceGxmProgramParameter *parameter);
unsigned int sceGxmProgramParameterGetComponentCount(const SceGxmProgramParameter *parameter);
unsigned int sceGxmProgramParameterGetArraySize(const SceGxmProgramParameter *parameter);

int sceGxmTextureInitSwizzled(SceGxmTexture *texture, const void *data, SceGxmTextureFormat texFormat,
                              unsigned int width, unsigned int height, unsigned int mipCount);
int sceGxmTextureInitLinear(SceGxmTexture *texture, const void *data, SceGxmTextureFormat texFormat,
                            unsigned int width, unsigned int height, unsigned int mipCount);
int sceGxmTextureInitCube(SceGxmTexture *texture, const void *data, SceGxmTextureFormat texFormat,
                          unsigned int width, unsigned int height, unsigned int mipCount);
int sceGxmTextureValidate(const SceGxmTexture *texture);
int sceGxmTextureSetMinFilter(SceGxmTexture *texture, SceGxmTextureFilter minFilter);
int sceGxmTextureSetMagFilter(SceGxmTexture *texture, SceGxmTextureFilter magFilter);
int sceGxmTextureSetMipFilter(SceGxmTexture *texture, SceGxmTextureMipFilter mipFilter);
int sceGxmTextureSetUAddrMode(SceGxmTexture *texture, SceGxmTextureAddrMode addrMode);
int sceGxmTextureSetVAddrMode(SceGxmTexture *texture, SceGxmTextureAddrMode addrMode);
int sceGxmTextureSetMipmapCount(SceGxmTexture *texture, unsigned int mipCount);

int sceGxmShaderPatcherRegisterProgram(SceGxmShaderPatcher *patcher, const SceGxmProgram *program,
                                      SceGxmShaderPatcherId *id);
int sceGxmShaderPatcherUnregisterProgram(SceGxmShaderPatcher *patcher, SceGxmShaderPatcherId id);
int sceGxmShaderPatcherCreateVertexProgram(SceGxmShaderPatcher *patcher, SceGxmShaderPatcherId id,
                                           const SceGxmVertexAttribute *attributes,
                                           unsigned int attributeCount,
                                           const SceGxmVertexStream *streams,
                                           unsigned int streamCount,
                                           SceGxmVertexProgram **vertexProgram);
int sceGxmShaderPatcherCreateFragmentProgram(SceGxmShaderPatcher *patcher, SceGxmShaderPatcherId id,
                                             SceGxmOutputRegisterFormat outputFormat,
                                             SceGxmMultisampleMode multisampleMode,
                                             const SceGxmBlendInfo *blendInfo,
                                             const SceGxmProgram *vertexProgram,
                                             SceGxmFragmentProgram **fragmentProgram);
int sceGxmShaderPatcherReleaseVertexProgram(SceGxmShaderPatcher *patcher,
                                            SceGxmVertexProgram *vertexProgram);
int sceGxmShaderPatcherReleaseFragmentProgram(SceGxmShaderPatcher *patcher,
                                              SceGxmFragmentProgram *fragmentProgram);

void sceGxmSetVertexProgram(SceGxmContext *context, const SceGxmVertexProgram *vertexProgram);
void sceGxmSetFragmentProgram(SceGxmContext *context, const SceGxmFragmentProgram *fragmentProgram);
int sceGxmSetVertexStream(SceGxmContext *context, unsigned int streamIndex, const void *streamData);
int sceGxmSetFragmentTexture(SceGxmContext *context, unsigned int textureIndex,
                             const SceGxmTexture *texture);
int sceGxmReserveVertexDefaultUniformBuffer(SceGxmContext *context, void **uniformBuffer);
int sceGxmReserveFragmentDefaultUniformBuffer(SceGxmContext *context, void **uniformBuffer);
int sceGxmSetUniformDataF(void *uniformBuffer, const SceGxmProgramParameter *parameter,
                          unsigned int componentOffset, unsigned int componentCount,
                          const float *sourceData);
int sceGxmDraw(SceGxmContext *context, SceGxmPrimitiveType primType, SceGxmIndexFormat indexType,
               const void *indexData, unsigned int indexCount);
void sceGxmSetViewportEnable(SceGxmContext *context, SceGxmViewportMode enable);
void sceGxmSetViewport(SceGxmContext *context, float xOffset, float xScale, float yOffset,
                       float yScale, float zOffset, float zScale);
void sceGxmSetCullMode(SceGxmContext *context, SceGxmCullMode mode);
void sceGxmSetTwoSidedEnable(SceGxmContext *context, SceGxmTwoSidedMode enable);
void sceGxmSetFrontDepthWriteEnable(SceGxmContext *context, SceGxmDepthWriteMode enable);
void sceGxmSetBackDepthWriteEnable(SceGxmContext *context, SceGxmDepthWriteMode enable);
void sceGxmSetFrontDepthFunc(SceGxmContext *context, SceGxmDepthFunc depthFunc);
void sceGxmSetBackDepthFunc(SceGxmContext *context, SceGxmDepthFunc depthFunc);
void sceGxmSetFrontStencilFunc(SceGxmContext *context, SceGxmStencilFunc func,
                               SceGxmStencilOp stencilFail, SceGxmStencilOp depthFail,
                               SceGxmStencilOp depthPass, unsigned char compareMask,
                               unsigned char writeMask);
void sceGxmSetBackStencilFunc(SceGxmContext *context, SceGxmStencilFunc func,
                              SceGxmStencilOp stencilFail, SceGxmStencilOp depthFail,
                              SceGxmStencilOp depthPass, unsigned char compareMask,
                              unsigned char writeMask);
void sceGxmSetFrontStencilRef(SceGxmContext *context, unsigned int sref);
void sceGxmSetBackStencilRef(SceGxmContext *context, unsigned int sref);

int sceGxmGetRenderTargetMemSize(const SceGxmRenderTargetParams *params, unsigned int *driverMemSize);
int sceGxmCreateRenderTarget(const SceGxmRenderTargetParams *params, SceGxmRenderTarget **renderTarget);
int sceGxmDestroyRenderTarget(SceGxmRenderTarget *renderTarget);
int sceGxmColorSurfaceInit(SceGxmColorSurface *surface, SceGxmColorFormat colorFormat,
                           SceGxmColorSurfaceType surfaceType, SceGxmColorSurfaceScaleMode scaleMode,
                           SceGxmOutputRegisterSize outputRegisterSize, unsigned int width,
                           unsigned int height, unsigned int strideInPixels, void *data);
int sceGxmDepthStencilSurfaceInit(SceGxmDepthStencilSurface *surface,
                                  SceGxmDepthStencilFormat depthStencilFormat,
                                  SceGxmDepthStencilSurfaceType surfaceType,
                                  unsigned int strideInSamples, void *depthData, void *stencilData);
void sceGxmDepthStencilSurfaceSetBackgroundDepth(SceGxmDepthStencilSurface *surface, float backgroundDepth);
void sceGxmDepthStencilSurfaceSetBackgroundStencil(SceGxmDepthStencilSurface *surface, unsigned char backgroundStencil);
int sceGxmBeginScene(SceGxmContext *context, unsigned int flags, const SceGxmRenderTarget *renderTarget,
                     const SceGxmValidRegion *validRegion, SceGxmSyncObject *vertexSyncObject,
                     SceGxmSyncObject *fragmentSyncObject, const SceGxmColorSurface *colorSurface,
                     const SceGxmDepthStencilSurface *depthStencil);
int sceGxmEndScene(SceGxmContext *context, const SceGxmNotification *vertexNotification,
                   const SceGxmNotification *fragmentNotification);

#ifdef __cplusplus
}
#endif

#endif /* V2D_GXM_MOCK_H */
