/* Host helper: encode a deterministic sine into a .qoa file (fixture generation only). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define QOA_IMPLEMENTATION
#define QOA_NO_STDIO
#include "qoa.h"

int main(int argc, char **argv)
{
    if (argc < 7) {
        fprintf(stderr, "usage: %s out.qoa rate channels frames freq amp\n", argv[0]);
        return 2;
    }
    const char *out = argv[1];
    int rate = atoi(argv[2]);
    int channels = atoi(argv[3]);
    int frames = atoi(argv[4]);
    double freq = atof(argv[5]);
    double amp = atof(argv[6]);
    if (channels < 1 || channels > 2 || frames <= 0 || rate <= 0) return 2;
    short *pcm = (short *)malloc((size_t)frames * (size_t)channels * sizeof(short));
    if (!pcm) return 1;
    for (int i = 0; i < frames; i++) {
        short v = (short)lround(amp * sin(2.0 * 3.141592653589793 * freq * (double)i / (double)rate));
        for (int c = 0; c < channels; c++) pcm[i * channels + c] = v;
    }
    qoa_desc desc;
    memset(&desc, 0, sizeof(desc));
    desc.channels = (unsigned int)channels;
    desc.samplerate = (unsigned int)rate;
    desc.samples = (unsigned int)frames;
    unsigned int size = 0;
    void *encoded = qoa_encode(pcm, &desc, &size);
    if (!encoded) {
        free(pcm);
        return 1;
    }
    FILE *f = fopen(out, "wb");
    if (!f) {
        free(encoded);
        free(pcm);
        return 1;
    }
    fwrite(encoded, 1, size, f);
    fclose(f);
    free(encoded);
    free(pcm);
    printf("qoa_encode: %s frames=%d rate=%d ch=%d bytes=%u\n", out, frames, rate, channels, size);
    return 0;
}
