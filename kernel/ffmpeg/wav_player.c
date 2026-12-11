#include "audio.h"
#include "console.h"
#include "ffmpeg_port.h"
#include "native_runtime.h"
#include "runtime.h"

#include <stdint.h>

static uint16_t le16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int16_t sample16(const uint8_t *p, uint16_t bytes) {
    switch (bytes) {
    case 1:
        return (int16_t)(((int)p[0] - 128) * 256);
    case 2:
        return (int16_t)le16(p);
    case 3: {
        int32_t v = (int32_t)p[0] | ((int32_t)p[1] << 8) | ((int32_t)p[2] << 16);
        if (v & 0x800000)
            v |= (int32_t)0xff000000;
        return (int16_t)(v >> 8);
    }
    case 4: {
        uint32_t u = le32(p);
        return (int16_t)(((int32_t)u) >> 16);
    }
    default:
        return 0;
    }
}

static int16_t float_sample(const uint8_t *p) {
    uint32_t u = le32(p);
    union {
        uint32_t u;
        float f;
    } value;
    value.u = u;
    if (value.f != value.f)
        return 0;
    if (value.f <= -1.0f)
        return -32768;
    if (value.f >= 1.0f)
        return 32767;
    return (int16_t)(value.f * 32767.0f);
}

static const uint8_t *find_chunk(const uint8_t *data, size_t size, const char name[4],
                                 size_t *chunk_size) {
    if (size < 12 || memcmp(data, "RIFF", 4) || memcmp(data + 8, "WAVE", 4))
        return 0;
    size_t pos = 12;
    while (pos + 8 <= size) {
        uint32_t n = le32(data + pos + 4);
        if (pos + 8 + n > size)
            return 0;
        if (!memcmp(data + pos, name, 4)) {
            *chunk_size = n;
            return data + pos + 8;
        }
        /* Past me: why add one here?
         * Present me: RIFF pads odd-sized chunks to a 16-bit boundary. Leave it.
         */
        pos += 8 + n + (n & 1);
    }
    return 0;
}

int ffmpeg_play_wav(const char *path) {
    if (!path || !*path)
        return -1;
    int fd = ph_open(path, PH_O_RDONLY);
    if (fd < 0)
        return -2;
    uint64_t size64;
    if (ph_fd_size(fd, &size64) || size64 < 44 || size64 > 32u * 1024u * 1024u) {
        ph_close(fd);
        return -3;
    }
    size_t size = (size_t)size64;
    uint8_t *data = ph_malloc(size);
    if (!data) {
        ph_close(fd);
        return -4;
    }
    int64_t got = ph_read(fd, data, size);
    ph_close(fd);
    if (got != (int64_t)size) {
        ph_free(data);
        return -5;
    }

    size_t fmt_size = 0, data_size = 0;
    const uint8_t *fmt = find_chunk(data, size, "fmt ", &fmt_size);
    const uint8_t *pcm = find_chunk(data, size, "data", &data_size);
    if (!fmt || fmt_size < 16 || !pcm || !data_size) {
        ph_free(data);
        return -6;
    }

    uint16_t format = le16(fmt);
    uint16_t channels = le16(fmt + 2);
    uint32_t rate = le32(fmt + 4);
    uint16_t block_align = le16(fmt + 12);
    uint16_t bits = le16(fmt + 14);
    if ((format != 1 && format != 3) || channels == 0 || channels > 8 ||
        rate < 8000 || rate > 192000) {
        ph_free(data);
        return -7;
    }
    if ((format == 1 && bits != 8 && bits != 16 && bits != 24 && bits != 32) ||
        (format == 3 && bits != 32)) {
        ph_free(data);
        return -7;
    }
    uint16_t bytes = format == 3 ? 4 : bits / 8;
    if (bytes == 0 || block_align != channels * bytes || data_size < block_align) {
        ph_free(data);
        return -8;
    }

    size_t input_frames = data_size / block_align;
    size_t frames = (input_frames * 48000ULL + rate - 1) / rate;
    if (!frames)
        frames = 1;
    size_t out_pos = 0;
    int result = 0;
    int16_t output[48000 * 2];

    while (out_pos < frames) {
        size_t block = frames - out_pos;
        if (block > 48000)
            block = 48000;
        for (size_t i = 0; i < block; i++) {
            uint64_t position = (uint64_t)(out_pos + i) * rate;
            size_t source = (size_t)(position / 48000);
            uint32_t fraction = (uint32_t)(position % 48000);
            size_t next = source + 1 < input_frames ? source + 1 : source;
            if (source >= input_frames)
                source = input_frames - 1;
            if (next >= input_frames)
                next = input_frames - 1;
            const uint8_t *first = pcm + source * block_align;
            const uint8_t *second = pcm + next * block_align;
            int32_t sums[2] = {0, 0};
            unsigned counts[2] = {0, 0};
            for (unsigned channel = 0; channel < channels; channel++) {
                int16_t a = format == 3 ? float_sample(first + channel * bytes)
                                        : sample16(first + channel * bytes, bytes);
                int16_t b = format == 3 ? float_sample(second + channel * bytes)
                                        : sample16(second + channel * bytes, bytes);
                int32_t interpolated =
                    (int32_t)a + (int32_t)(((int64_t)(b - a) * fraction) / 48000);
                unsigned side = channels == 1 ? 0 : channel & 1;
                sums[side] += interpolated;
                counts[side]++;
            }
            if (!counts[1]) {
                sums[1] = sums[0];
                counts[1] = counts[0];
            }
            output[2 * i] = (int16_t)(sums[0] / (int32_t)counts[0]);
            output[2 * i + 1] = (int16_t)(sums[1] / (int32_t)counts[1]);
        }
        if (audio_play(output, block) != 0) {
            result = -9;
            break;
        }
        out_pos += block;
    }
    ph_free(data);
    return result;
}

static const char *wav_argument(char *args) {
    if (!args)
        return 0;
    while (*args == ' ')
        args++;
    if (args[0] == '-' && args[1] == 'i' && (args[2] == ' ' || args[2] == 0)) {
        args += 2;
        while (*args == ' ')
            args++;
    }
    return *args ? args : 0;
}

static int has_extension(const char *path, const char *extension) {
    const char *dot = 0;
    for (const char *p = path; *p; p++) {
        if (*p == '.')
            dot = p;
        if (*p == '/' || *p == '\\')
            dot = 0;
    }
    if (!dot)
        return 0;
    while (*dot && *extension) {
        char a = *dot++, b = *extension++;
        if (a >= 'a' && a <= 'z')
            a -= 'a' - 'A';
        if (b >= 'a' && b <= 'z')
            b -= 'a' - 'A';
        if (a != b)
            return 0;
    }
    return !*dot && !*extension;
}

void command_media(char *args) {
    const char *path = wav_argument(args);
    if (!path) {
        console_writeln("Usage: media FILE.WAV|FILE.MP3");
        return;
    }
    if (has_extension(path, ".MP4") || has_extension(path, ".M4V") || has_extension(path, ".MOV")) {
        console_writeln("MP4 video playback is not available; HEVC is not installed.");
        return;
    }
    int mp3 = has_extension(path, ".MP3");
    if (has_extension(path, ".WAV")) {
        int fd = ph_open(path, PH_O_RDONLY);
        uint8_t header[4];
        int64_t count = fd < 0 ? -1 : ph_read(fd, header, sizeof header);
        if (fd >= 0)
            ph_close(fd);
        if (count != (int64_t)sizeof header) {
            console_writeln("Media player: cannot read media header.");
            return;
        }
        if (!memcmp(header, "RIFF", 4)) {
            mp3 = 0;
        } else if (header[0] == 'I' && header[1] == 'D' && header[2] == '3') {
            mp3 = 1;
        } else if (header[0] == 0xff && (header[1] & 0xe0) == 0xe0) {
            mp3 = 1;
        } else {
            console_writeln("Unsupported container or invalid WAV/MP3 file.");
            return;
        }
    } else if (!mp3) {
        console_writeln("Unsupported media type; use a WAV or MP3 file.");
        return;
    }
    int result = mp3 ? phobos_play_mp3(path) : ffmpeg_play_wav(path);
    if (result == 0) {
        console_write(mp3 ? "PhobOS media player: played MP3 "
                          : "PhobOS media player: played WAV ");
        console_writeln(path);
    } else if (result == -6) {
        console_writeln(
            mp3 ? "Invalid MP3 stream or decoder rejected the audio."
                : "Unsupported container or invalid WAV; MP4/HEVC video is unavailable.");
    } else if (result == -7 || result == -8) {
        console_writeln(mp3 ? "MP3 audio playback failed." : "Unsupported WAV audio format.");
    } else if (result == -9) {
        console_writeln("Media player: AC97 playback failed.");
    } else {
        console_writeln("Media player: cannot open or read file.");
    }
}

void command_ffmpeg(char *args) { command_media(args); }

void command_ffplay(char *args) { command_media(args); }
