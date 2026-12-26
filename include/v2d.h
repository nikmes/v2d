#ifndef V2D_H
#define V2D_H

#ifdef __cplusplus
extern "C" {
#endif

#include "raylib.h"

#define V2D_VERSION_STRING "2.1.0"

/* Library version string (e.g. "0.1.0"). */
const char *v2d_version(void);

/* Build identifier including the source revision and build time. */
const char *v2d_build_id(void);

/* Writable per-app data directory: "ux0:data/VITD00001". */
const char *v2d_user_dir(void);

/* Request the main loop to finish (WindowShouldClose() becomes true). */
void v2d_request_close(void);

/* Display pacing: 1 = 60 Hz, 2 = 30 Hz, 0 = uncapped (measurement only). */
void v2d_set_vblank_interval(int vblanks);

/* Record an axis-aligned solid quad in the current frame (rgba = 0xRRGGBBAA, straight alpha). */
void v2d_draw_quad(float x, float y, float w, float h, unsigned int rgba);

/* Canonical physical pad bits (V2dInputState.pad_*; platform-neutral, not SceCtrl bits). */
#define V2D_PAD_SELECT   (1u << 0)
#define V2D_PAD_START    (1u << 1)
#define V2D_PAD_UP       (1u << 2)
#define V2D_PAD_RIGHT    (1u << 3)
#define V2D_PAD_DOWN     (1u << 4)
#define V2D_PAD_LEFT     (1u << 5)
#define V2D_PAD_TRIANGLE (1u << 6)
#define V2D_PAD_CIRCLE   (1u << 7)
#define V2D_PAD_CROSS    (1u << 8)
#define V2D_PAD_SQUARE   (1u << 9)
#define V2D_PAD_L1       (1u << 10)
#define V2D_PAD_R1       (1u << 11)
#define V2D_PAD_L2       (1u << 12)
#define V2D_PAD_R2       (1u << 13)
#define V2D_PAD_L3       (1u << 14)
#define V2D_PAD_R3       (1u << 15)

#define V2D_INPUT_MAX_GAMEPADS 4
#define V2D_INPUT_MAX_TOUCH_POINTS 8

/* Read-only input snapshot for the current frame (S07 extension). */
typedef struct V2dInputState {
    unsigned long long timestamp_us;
    unsigned int pad_down;     /* canonical V2D_PAD_* bits, gamepad 0 */
    unsigned int pad_pressed;
    unsigned int pad_released;
    float axis[6];             /* GAMEPAD_AXIS_* values for gamepad 0 */
    int touch_count;
    int touch_id[V2D_INPUT_MAX_TOUCH_POINTS];
    float touch_x[V2D_INPUT_MAX_TOUCH_POINTS];
    float touch_y[V2D_INPUT_MAX_TOUCH_POINTS];
    int gamepad_count;
    unsigned int gamepad_ready_mask;
} V2dInputState;

/* Audio statistics (S08); zeroed when the audio device is not initialized. */
typedef struct V2dAudioStats {
    unsigned int sounds_live;
    unsigned int sounds_loaded_total;
    unsigned int sounds_freed_total;
    unsigned int voices_active;
    unsigned int voices_peak;
    unsigned int clipped;
    unsigned int buffers;
    unsigned int frames;
    unsigned int mix_us_avg;
    unsigned int mix_us_max;
    unsigned int xruns;
    unsigned int output_errors;
    unsigned int reopens;
    unsigned int stolen;
    unsigned int mem_used;
    unsigned int mem_peak;
    unsigned int music_live;
    unsigned int music_underruns;
    unsigned int decode_errors;
    unsigned int music_mem_used;
    unsigned int music_mem_peak;
    unsigned int streams_live;
    unsigned int stream_underruns;
} V2dAudioStats;

void v2d_audio_stats(V2dAudioStats *out);

/* Pointer to the current frame's input snapshot (valid until the next poll). */
const V2dInputState *v2d_input(void);

/* Per-axis stick deadzone (default 0.2, clamped to 0..0.9; 0 disables). */
void v2d_set_input_deadzone(float deadzone);

/* Enable/disable rear touch panel sampling (off by default). */
void v2d_set_rear_touch(int enable);

/* Close the current batch run without submitting (submission happens in EndDrawing). */
void v2d_flush(void);

/* S10 extensions */
typedef struct V2dStats {
    unsigned int frames;
    unsigned int draws;
    unsigned int vertices;
    unsigned int commands;
    unsigned int texture_switches;
    unsigned int program_switches;
    unsigned int textures_live;
    unsigned int texture_bytes;
    unsigned int texture_peak_bytes;
    unsigned int text_fonts;
    unsigned int text_glyphs;
    unsigned int text_pages;
    unsigned int text_bytes;
    unsigned int audio_buffers;
    unsigned int audio_voices;
    unsigned int audio_xruns;
} V2dStats;
void v2d_stats(V2dStats *out);

typedef struct V2dTextureStats {
    unsigned int live;
    unsigned int bytes;
    unsigned int peak_bytes;
    unsigned int created;
    unsigned int freed;
} V2dTextureStats;
void v2d_texture_get_stats(V2dTextureStats *out);

typedef struct V2dMemoryStats {
    unsigned int cdram_used;
    unsigned int cdram_peak;
    unsigned int cdram_total;
    unsigned int main_used;
    unsigned int main_peak;
    unsigned int main_total;
    unsigned int audio_used;
    unsigned int audio_peak;
    unsigned int audio_total;
} V2dMemoryStats;
void v2d_memory_stats(V2dMemoryStats *out);

typedef struct V2dSprite {
    Rectangle source;
    Vector2 position;
    float rotation;
    float scale;
    Color tint;
} V2dSprite;
void v2d_draw_sprites(Texture2D texture, const V2dSprite *sprites, int count);

typedef struct V2dAtlasEntry {
    int x;
    int y;
    int w;
    int h;
} V2dAtlasEntry;
typedef struct V2dAtlas V2dAtlas;
V2dAtlas *v2d_atlas_create(int width, int height, int padding, int max_entries);
int v2d_atlas_add(V2dAtlas *atlas, int w, int h, V2dAtlasEntry *out);
int v2d_atlas_finalize(V2dAtlas *atlas);
int v2d_atlas_count(const V2dAtlas *atlas);
const V2dAtlasEntry *v2d_atlas_entries(const V2dAtlas *atlas);
void v2d_atlas_free(V2dAtlas *atlas);

const char *v2d_last_error(void);
void v2d_screenshot(const char *fileName);

/* S21 native 2D effects: draw a texture (typically a RenderTexture2D scene) through
 * a built-in SceGxm effect pass. NONE draws the plain textured quad (same as
 * DrawTexturePro with WHITE tint). params == NULL uses { strength = 1.0f, time = 0.0f };
 * strength is clamped to [0,1]; uses the current blend mode and painter order. */
typedef enum V2dEffect {
    V2D_EFFECT_NONE = 0,
    V2D_EFFECT_SCANLINES,
    V2D_EFFECT_VIGNETTE,
    V2D_EFFECT_CRT,
    V2D_EFFECT_DESATURATE,
    V2D_EFFECT_PIXELATE,
    V2D_EFFECT_COUNT
} V2dEffect;

typedef struct V2dEffectParams {
    float strength;
    float time;
} V2dEffectParams;

void v2d_effect_draw(Texture2D texture, Rectangle source, Rectangle dest,
                     V2dEffect effect, const V2dEffectParams *params);

/* S23 additive 2D transitions: draw `from` -> `to` through a built-in transition
 * pass. NONE draws the plain `to` image; params == NULL uses { progress = 1.0f,
 * time = 0.0f }; progress is clamped to [0,1] (NaN -> 0); current blend and painter
 * order; both textures must be valid (invalid/cube skips with one-time warning). */
typedef enum V2dTransition {
    V2D_TRANSITION_NONE = 0,
    V2D_TRANSITION_FADE,
    V2D_TRANSITION_DISSOLVE,
    V2D_TRANSITION_WIPE_LEFT,   /* `to` left of the progress edge */
    V2D_TRANSITION_WIPE_RIGHT,  /* `to` right of the progress edge */
    V2D_TRANSITION_WIPE_UP,     /* `to` above the progress edge (uv.y < progress) */
    V2D_TRANSITION_WIPE_DOWN,   /* `to` below the progress edge (uv.y > progress) */
    V2D_TRANSITION_COUNT
} V2dTransition;

typedef struct V2dTransitionParams {
    float progress;
    float time;
} V2dTransitionParams;

void v2d_transition_draw(Texture2D from, Texture2D to, Rectangle source, Rectangle dest,
                         V2dTransition transition, const V2dTransitionParams *params);

/* S23 additive colour grading: brightness/contrast/saturation on a texture quad.
 * params == NULL uses identity {1,1,1}; each value is clamped to [0,2] (NaN -> 1). */
typedef struct V2dGradeParams {
    float brightness;
    float contrast;
    float saturation;
} V2dGradeParams;

void v2d_grade_draw(Texture2D texture, Rectangle source, Rectangle dest,
                    const V2dGradeParams *params);

/* S18 profiling extensions: opt-in spans compiled in only with V2D_PROFILING=1.
 * Calls are safe in any build (zeroed stats / enabled=0 when built without spans). */
typedef enum V2dProfSpan {
    V2D_PROF_SPAN_FRAME = 0,
    V2D_PROF_SPAN_RECORD,
    V2D_PROF_SPAN_SUBMIT,
    V2D_PROF_SPAN_WAIT,
    V2D_PROF_SPAN_AUDIO_MIX,
    V2D_PROF_SPAN_AUDIO_DECODE,
    V2D_PROF_SPAN_INPUT,
    V2D_PROF_SPAN_COUNT
} V2dProfSpan;

typedef struct V2dProfSpanStats {
    unsigned int samples;
    unsigned int last_us;
    unsigned int avg_us;
    unsigned int min_us;
    unsigned int max_us;
} V2dProfSpanStats;

typedef struct V2dProfStats {
    unsigned int frame;
    int enabled;
    V2dProfSpanStats span[V2D_PROF_SPAN_COUNT];
} V2dProfStats;

void v2d_prof_begin(int span);
void v2d_prof_end(int span);
void v2d_prof_reset(void);
void v2d_prof_get_stats(V2dProfStats *out);
void v2d_prof_log(void);
void v2d_prof_draw_hud(int x, int y);

#if defined(V2D_PROFILING) && V2D_PROFILING
    #define V2D_PROF_BEGIN(span) v2d_prof_begin(span)
    #define V2D_PROF_END(span) v2d_prof_end(span)
#else
    #define V2D_PROF_BEGIN(span) ((void)0)
    #define V2D_PROF_END(span) ((void)0)
#endif

#ifdef __cplusplus
}
#endif

#endif /* V2D_H */
