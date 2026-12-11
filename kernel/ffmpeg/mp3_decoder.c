#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

#include "audio.h"
#include "native_runtime.h"

#include <limits.h>

int phobos_play_mp3(const char *path) {
    if (!path || !*path)
        return -1;

    int fd = ph_open(path, PH_O_RDONLY);
    if (fd < 0)
        return -2;

    uint64_t size64;
    if (ph_fd_size(fd, &size64) || size64 < 4 || size64 > 32u * 1024u * 1024u) {
        ph_close(fd);
        return -3;
    }

    uint8_t *input = ph_malloc((size_t)size64);
    if (!input) {
        ph_close(fd);
        return -4;
    }

    int64_t bytes_read = ph_read(fd, input, (size_t)size64);
    ph_close(fd);
    if (bytes_read != (int64_t)size64) {
        ph_free(input);
        return -5;
    }

    mp3dec_t decoder;
    mp3dec_init(&decoder);
    mp3d_sample_t samples[MINIMP3_MAX_SAMPLES_PER_FRAME];
    static int16_t output[48000 * 2];
    size_t position = 0;
    size_t output_frames = 0;
    uint64_t resample_remainder = 0;
    unsigned previous_rate = 0;
    size_t decoded_frames = 0;
    int result = 0;

    while (position < (size_t)bytes_read) {
        mp3dec_frame_info_t info = {0};
        size_t remaining = (size_t)bytes_read - position;
        int available = remaining > INT_MAX ? INT_MAX : (int)remaining;
        int decoded = mp3dec_decode_frame(&decoder, input + position, available, samples, &info);
        if (info.frame_bytes <= 0 || (size_t)info.frame_bytes > remaining)
            break;
        position += (size_t)info.frame_bytes;
        if (decoded <= 0)
            continue;

        if (info.layer != 3 || (info.channels != 1 && info.channels != 2) || info.hz < 8000 ||
            info.hz > 48000 || decoded > MINIMP3_MAX_SAMPLES_PER_FRAME / info.channels) {
            result = -6;
            break;
        }

        if (previous_rate != (unsigned)info.hz) {
            resample_remainder = 0;
            previous_rate = (unsigned)info.hz;
        }
        uint64_t scaled = (uint64_t)(unsigned)decoded * 48000 + resample_remainder;
        size_t converted = (size_t)(scaled / (unsigned)info.hz);
        resample_remainder = scaled % (unsigned)info.hz;

        for (size_t i = 0; i < converted; i++) {
            uint64_t source_position = (uint64_t)i * (unsigned)info.hz;
            size_t source = (size_t)(source_position / 48000);
            uint32_t fraction = (uint32_t)(source_position % 48000);
            if (source >= (size_t)decoded)
                source = (size_t)decoded - 1;
            size_t next = source + 1 < (size_t)decoded ? source + 1 : source;
            int32_t left = samples[source * info.channels];
            int32_t right = info.channels == 1 ? left : samples[source * 2 + 1];
            int32_t next_left = samples[next * info.channels];
            int32_t next_right = info.channels == 1 ? next_left : samples[next * 2 + 1];
            left += (int32_t)(((int64_t)(next_left - left) * fraction) / 48000);
            right += (int32_t)(((int64_t)(next_right - right) * fraction) / 48000);
            output[output_frames * 2] = (int16_t)left;
            output[output_frames * 2 + 1] = (int16_t)right;
            output_frames++;

            if (output_frames == 48000) {
                if (audio_play(output, output_frames) != 0) {
                    result = -7;
                    break;
                }
                output_frames = 0;
            }
        }
        if (result)
            break;
        decoded_frames++;
    }

    if (!result && output_frames && audio_play(output, output_frames) != 0)
        result = -7;
    if (!result && !decoded_frames)
        result = -6;
    ph_free(input);
    return result;
}
/* The padding byte is real. Past me has already tried to delete it. */
