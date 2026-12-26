#ifndef V2D_MIXER_H
#define V2D_MIXER_H

#include <stdint.h>

#include "raylib.h"
#include "v2d_music.h"

#define V2D_MIX_VOICES 32
#define V2D_MIX_FADE_FRAMES 32
#define V2D_MIX_SAMPLE_RATE 48000
#define V2D_MIX_CHANNELS 2
#define V2D_MIX_MAX_PROCESSORS 8
#define V2D_MIX_SRC_SOUNDS 128
#define V2D_MIX_SRC_MUSIC 8
#define V2D_MIX_SRC_STREAMS 4
#define V2D_MIX_SRC_MUSIC_BASE V2D_MIX_SRC_SOUNDS
#define V2D_MIX_SRC_STREAM_BASE (V2D_MIX_SRC_SOUNDS + V2D_MIX_SRC_MUSIC)
#define V2D_MIX_SRC_COUNT (V2D_MIX_SRC_SOUNDS + V2D_MIX_SRC_MUSIC + V2D_MIX_SRC_STREAMS)
#define V2D_MIX_EXT_MAX_FRAMES 512

enum { V2D_MIX_LOOP_NONE = 0, V2D_MIX_LOOP_WHOLE = 1, V2D_MIX_LOOP_RANGE = 2 };
enum { V2D_MIX_FADE_NONE = 0, V2D_MIX_FADE_ATTACK = 1, V2D_MIX_FADE_RELEASE = 2 };

typedef struct V2dMixerVoice {
    int active;
    int paused;
    int slot;
    uint32_t gen;
    int is_music;
    V2dMusicShared *music;
    double frames_accum;
    uint32_t underrun_seq;
    const int16_t *pcm;
    uint32_t frames;
    uint32_t rate;
    int channels;
    float volume;
    float pitch;
    float pan;
    double pos;
    uint64_t start_seq;
    int fade;
    int fade_pos;
    int stopping;
    int loop;
    uint32_t loop_start;
    uint32_t loop_end;
    volatile int *owner_playing;
} V2dMixerVoice;

typedef struct V2dMixer {
    V2dMixerVoice voices[V2D_MIX_VOICES];
    float master;
    uint64_t seq;
    uint32_t stolen;
    uint32_t voices_peak;
    uint64_t clipped;
    uint32_t render_seq;
    AudioCallback procs[V2D_MIX_SRC_COUNT][V2D_MIX_MAX_PROCESSORS];
    uint8_t proc_count[V2D_MIX_SRC_COUNT];
    AudioCallback mixed_procs[V2D_MIX_MAX_PROCESSORS];
    uint8_t mixed_count;
    int processors_active;
} V2dMixer;

void v2d__mixer_init(V2dMixer *m);
void v2d__mixer_render(V2dMixer *m, int16_t *out, int frames);
int v2d__mixer_start_voice(V2dMixer *m, int slot, uint32_t gen, const int16_t *pcm,
                           uint32_t frames, uint32_t rate, int channels, float volume,
                           float pitch, float pan, int loop, uint32_t loop_start,
                           uint32_t loop_end, volatile int *owner_playing);
void v2d__mixer_stop_slot(V2dMixer *m, int slot);
void v2d__mixer_kill_slot(V2dMixer *m, int slot);
void v2d__mixer_pause_slot(V2dMixer *m, int slot);
void v2d__mixer_resume_slot(V2dMixer *m, int slot);
void v2d__mixer_set_volume(V2dMixer *m, int slot, float volume);
void v2d__mixer_set_pitch(V2dMixer *m, int slot, float pitch);
void v2d__mixer_set_pan(V2dMixer *m, int slot, float pan);
void v2d__mixer_set_master(V2dMixer *m, float master);
int v2d__mixer_active_voices(const V2dMixer *m);
int v2d__mixer_start_music(V2dMixer *m, int music_slot, uint32_t gen, V2dMusicShared *ms,
                           float volume, float pitch, float pan);
void v2d__mixer_kill_music(V2dMixer *m, int music_slot);
void v2d__mixer_pause_music(V2dMixer *m, int music_slot);
void v2d__mixer_resume_music(V2dMixer *m, int music_slot);
void v2d__mixer_set_volume_music(V2dMixer *m, int music_slot, float volume);
void v2d__mixer_set_pitch_music(V2dMixer *m, int music_slot, float pitch);
void v2d__mixer_set_pan_music(V2dMixer *m, int music_slot, float pan);
void v2d__mixer_music_epoch(V2dMixer *m, int music_slot, uint64_t seek_pos);
void v2d__mixer_stop_slot_immediate(V2dMixer *m, int slot);
int v2d__mixer_attach_processor(V2dMixer *m, int source, AudioCallback cb);
int v2d__mixer_detach_processor(V2dMixer *m, int source, AudioCallback cb);
void v2d__mixer_clear_processor_source(V2dMixer *m, int source);
int v2d__mixer_attach_mixed(V2dMixer *m, AudioCallback cb);
int v2d__mixer_detach_mixed(V2dMixer *m, AudioCallback cb);

#endif /* V2D_MIXER_H */
