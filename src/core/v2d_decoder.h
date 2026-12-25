#ifndef V2D_DECODER_H
#define V2D_DECODER_H

#include <stdint.h>

typedef enum V2dDecoderType {
    V2D_DEC_NONE = 0,
    V2D_DEC_WAV = 1,
    V2D_DEC_OGG = 2,
    V2D_DEC_MP3 = 4,
    V2D_DEC_QOA = 5
} V2dDecoderType;

typedef struct V2dDecoder {
    int type;
    uint32_t rate;
    uint32_t channels;
    uint32_t total_frames;
    uint32_t position;
    void *ctx;
} V2dDecoder;

int v2d__decoder_open(V2dDecoder *dec, const char *ext, const uint8_t *data, int size);
int v2d__decoder_read(V2dDecoder *dec, int16_t *out, int frames);
int v2d__decoder_seek(V2dDecoder *dec, uint32_t frame, uint32_t *actual);
void v2d__decoder_close(V2dDecoder *dec);
int v2d__decoder_type_from_ext(const char *ext);

#endif /* V2D_DECODER_H */
