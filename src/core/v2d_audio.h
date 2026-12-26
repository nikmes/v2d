#ifndef V2D_AUDIO_H
#define V2D_AUDIO_H

#include <stddef.h>
#include <stdint.h>

#include "raylib.h"
#include "v2d.h"

#define V2D_AUDIO_SAMPLE_RATE 48000
#define V2D_AUDIO_CHANNELS 2
#define V2D_AUDIO_BUFFER_FRAMES 512
#define V2D_AUDIO_BLOCK_BYTES (4u * 1024u * 1024u)
#define V2D_AUDIO_MAX_SOUNDS 128
#define V2D_AUDIO_MAX_STREAMS 4
#define V2D_AUDIO_STREAM_MIN_RING 4096u
#define V2D_AUDIO_STREAM_DEFAULT_CHUNK 1024
#define V2D_AUDIO_MAX_VOICES 32
#define V2D_AUDIO_CMD_QUEUE 128
#define V2D_AUDIO_FADE_FRAMES 32

typedef struct V2dAudioPlatformOps {
    void *ctx;
    int (*start)(void *ctx);
    void (*stop_thread)(void *ctx);
    void (*free_block)(void *ctx);
    void (*sleep_ms)(void *ctx, int ms);
} V2dAudioPlatformOps;

/* Core lifecycle (platform calls attach/start; host tests attach directly). */
int v2d__audio_core_attach(void *block, size_t bytes);
void v2d__audio_core_shutdown(void);
void v2d__audio_set_thread_mode(int threaded);
void v2d__audio_process_commands(void);
void v2d__audio_render(int16_t *out, int frames);
int v2d__audio_stop_requested(void);
void v2d__audio_request_shutdown(void);
void v2d__audio_record_mix(uint32_t us);
void v2d__audio_record_output_error(void);
void v2d__audio_record_reopen(void);

/* Music streaming service (called by the platform decode thread / host tests). */
void v2d__audio_music_service(void);
int v2d__audio_music_busy(void);

/* Internal loop helper used by S09 Music tests (Sound API has no loop setter). */
void v2d__audio_set_loop(Sound sound, int mode, unsigned int start, unsigned int end);

/* Raw command ring access for host tests. */
uint32_t v2d__audio_cmd_push_raw(uint32_t op, uint32_t slot_gen, float arg);
int v2d__audio_cmd_pop_raw(uint32_t *op, uint32_t *slot_gen, float *arg);

#endif /* V2D_AUDIO_H */
