/* Intel ICH AC'97 PCM output. QEMU: -device AC97,audiodev=snd.
 * Identity-mapped DMA below 4 GiB; completion is polled, no IRQ registration. */
#include "audio.h"
#include "boot_trace.h"
#include "console.h"
#include "io.h"
#include "runtime.h"
#include "timer.h"

static uint16_t mixer, busmaster;
struct descriptor {
    uint32_t address;
    uint32_t samples;
};
static struct descriptor descriptors[32] __attribute__((aligned(16)));
static int16_t pcm[48000 * 2] __attribute__((aligned(16)));
static uint32_t config_read(unsigned b, unsigned d, unsigned f, unsigned reg) {
    outl(0xcf8, 0x80000000u | (b << 16) | (d << 11) | (f << 8) | (reg & 0xfc));
    return inl(0xcfc);
}
static void config_write(unsigned b, unsigned d, unsigned f, unsigned reg, uint32_t value) {
    outl(0xcf8, 0x80000000u | (b << 16) | (d << 11) | (f << 8) | (reg & 0xfc));
    outl(0xcfc, value);
}
int audio_init(void) {
    if (busmaster)
        return 0;
    for (unsigned b = 0; b < 256; b++)
        for (unsigned d = 0; d < 32; d++)
            for (unsigned f = 0; f < 8; f++) {
                uint32_t id = config_read(b, d, f, 0);
                if (id != 0x24158086u)
                    continue;
                uint32_t m = config_read(b, d, f, 0x10), bm = config_read(b, d, f, 0x14);
                if (!(m & 1) || !(bm & 1) || !(m & 0xfffc) || !(bm & 0xfffc))
                    continue;
                /* Enable I/O space and PCI bus mastering; preserve other command bits. */
                config_write(b, d, f, 4, (config_read(b, d, f, 4) & 0xffffu) | 5u);
                mixer = (uint16_t)(m & 0xfffc);
                busmaster = (uint16_t)(bm & 0xfffc);
                outl(busmaster + 0x2c, 2);
                uint32_t start = timer_get_ticks();
                while (!(inl(busmaster + 0x30) & 0x100)) {
                    if ((uint32_t)(timer_get_ticks() - start) > 1000) {
                        busmaster = 0;
                        return -1;
                    }
                    timer_sleep(1);
                }
                outw(mixer, 0);             /* Codec reset. */
                outw(mixer + 0x02, 0x0808); /* Master -12 dB, unmuted. */
                outw(mixer + 0x18, 0);      /* PCM out unmuted. */
                outw(mixer + 0x2a, 0);      /* Fixed 48 kHz, stereo. */
                boot_trace("[AUDIO] Intel AC97 ready (48000 Hz stereo)\r\n");
                return 0;
            }
    return -1;
}
int audio_play(const int16_t *samples, size_t frames) {
    if (!samples || !frames || frames > 48000 || audio_init())
        return -1;
    if ((uintptr_t)pcm > UINT32_MAX || (uintptr_t)descriptors > UINT32_MAX)
        return -1;
    if (samples != pcm)
        memcpy(pcm, samples, frames * 2 * sizeof(int16_t));
    outb(busmaster + 0x1b, 0);
    outb(busmaster + 0x1b, 2);
    uint32_t start = timer_get_ticks();
    while (inb(busmaster + 0x1b) & 2) {
        if ((uint32_t)(timer_get_ticks() - start) > 100)
            return -1;
    }
    size_t words = frames * 2, offset = 0;
    unsigned count = 0;
    while (words) {
        unsigned chunk = words > 32768 ? 32768 : (unsigned)words;
        descriptors[count].address = (uint32_t)(uintptr_t)(pcm + offset);
        descriptors[count].samples = chunk;
        count++;
        words -= chunk;
        offset += chunk;
    }
    __asm__ volatile("mfence" ::: "memory");
    outw(busmaster + 0x16, 0x1c);
    outl(busmaster + 0x10, (uint32_t)(uintptr_t)descriptors);
    outb(busmaster + 0x15, (uint8_t)(count - 1));
    outb(busmaster + 0x1b, 1);
    start = timer_get_ticks();
    int result = -1;
    while ((uint32_t)(timer_get_ticks() - start) < 2000) {
        uint16_t status = inw(busmaster + 0x16);
        if (status & 0x10)
            break;
        if (status & 4) {
            result = 0;
            break;
        }
        timer_sleep(1);
    }
    outb(busmaster + 0x1b, 0);
    outw(busmaster + 0x16, 0x1c);
    boot_trace(result ? "[AUDIO] DMA FAIL\r\n" : "[AUDIO] DMA PASS\r\n");
    return result;
}
int audio_tone(unsigned frequency, unsigned milliseconds) {
    if (frequency < 20 || frequency > 12000 || !milliseconds || milliseconds > 1000)
        return -1;
    size_t frames = (size_t)milliseconds * 48;
    for (size_t i = 0; i < frames; i++) {
        /* Triangle waveform at moderate volume; short fade avoids clicks. */
        unsigned phase = (unsigned)((i * frequency * 65536ULL / 48000) & 65535);
        int value = phase < 32768 ? (int)phase * 2 - 32768 : 98303 - (int)phase * 2;
        value /= 8;
        size_t fade = frames / 2 < 240 ? frames / 2 : 240;
        if (fade && i < fade)
            value = value * (int)i / (int)fade;
        if (fade && frames - 1 - i < fade)
            value = value * (int)(frames - 1 - i) / (int)fade;
        pcm[2 * i] = pcm[2 * i + 1] = (int16_t)value;
    }
    return audio_play(pcm, frames);
}
void command_audio(char *args) {
    (void)args;
    console_writeln(audio_tone(440, 500) ? "AC97 audio unavailable or playback failed."
                                         : "AC97: 440 Hz tone played.");
}
