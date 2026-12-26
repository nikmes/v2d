#ifndef V2D_MUSIC_H
#define V2D_MUSIC_H

#include <stdint.h>

#define V2D_AUDIO_MAX_MUSIC 8
#define V2D_MUSIC_RING_BYTES (64u * 1024u)
#define V2D_MUSIC_DECODE_CHUNK 4096u
#define V2D_MUSIC_CMD_QUEUE 32u
#define V2D_MUSIC_MAX_COMPRESSED (32u * 1024u * 1024u)

enum {
    V2D_SAMPLE_S16 = 0,
    V2D_SAMPLE_U8 = 1,
    V2D_SAMPLE_F32 = 2
};

/* Shared stream state between decode thread (producer), mixer (consumer) and main. */
typedef struct V2dMusicShared {
    int16_t *ring;                 /* V2D_MUSIC_RING_BYTES in the audio block */
    uint32_t capacity_frames;      /* power of two */
    uint32_t rate;
    uint32_t total_frames;
    int channels;
    int format;                    /* V2D_SAMPLE_* (ring element format) */
    volatile int state;            /* 0 stopped, 1 playing, 2 paused */
    volatile int looping;
    volatile int eof;
    volatile uint32_t epoch;       /* decode publishes on seek/rewind */
    volatile uint32_t epoch_ack;   /* mixer acknowledges */
    volatile uint64_t seek_pos;    /* source frame for the new epoch */
    volatile uint64_t write_pos;   /* decode-owned (source frames) */
    volatile uint64_t read_pos;    /* mixer-owned (source frames) */
    volatile uint64_t frames_played;
    volatile int primed;           /* decode wrote data in the current epoch */
    volatile uint32_t underruns;
    volatile uint32_t decode_errors;
} V2dMusicShared;

enum {
    V2D_MUSIC_STOPPED = 0,
    V2D_MUSIC_PLAYING = 1,
    V2D_MUSIC_PAUSED = 2
};

#endif /* V2D_MUSIC_H */
