/* Renders every sound cue to OUTPUT_DIR/<name>.wav (mono, 16-bit, 44.1 kHz). */
#include "pb_sfx.h"

#include <stdio.h>

int main(int argc, char **argv)
{
    static int16_t buf[PB_SFX_MAX_FRAMES];
    unsigned cue;
    if (argc != 2) {
        fputs("usage: gen_audio OUTPUT_DIR\n", stderr);
        return 2;
    }
    for (cue = 0; cue < PB_CUE_COUNT; ++cue) {
        char path[4096];
        size_t n = pb_sfx_render(cue, buf, PB_SFX_MAX_FRAMES);
        int len = snprintf(path, sizeof(path), "%s/%s.wav", argv[1], pb_sfx_name(cue));
        if (n == 0 || len <= 0 || (size_t)len >= sizeof(path) || !pb_wav_write(path, buf, n, PB_SFX_RATE)) {
            fprintf(stderr, "gen_audio: failed on cue %s\n", pb_sfx_name(cue));
            return 1;
        }
    }
    printf("wrote %u cues to %s\n", (unsigned)PB_CUE_COUNT, argv[1]);
    return 0;
}
