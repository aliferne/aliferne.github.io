#include <stdint.h>
#include <stdio.h>
#include <math.h>

#define D(fmt, ...)                                                             \
    do {                                                                        \
        fprintf(stderr, "\033[32m[DEBUG] " fmt "\033[0m", ##__VA_ARGS__);       \
    } while (0)


// !cc -DUNIFORMED_GAIN -shared -fPIC -lm gain.c -o libgain.so && python main.py
// avaliable definitions: -DUNIFORMED_GAIN, -DSPECIFIC_GAIN, -DCLAMP
int change_vol(uint8_t *buf, size_t n, float volume)
{
    int retval = 0; // 0x-1: uniformed, 0x-0: specific, 0x1-: clamp
    float k = (1.0f - (volume) / 100.0f);
    float dB = 0.0f;
    float gain = 0.0f;
    retval |= 1;
    dB = k * (-96.0f);
    gain = powf(10, dB / 20);
    D("\033[31mvolume: %.2f, dB: %.2f, gain: %.2f\n", volume, dB, gain);

    size_t samples = n / 2;
    for (size_t i = 0; i < samples; i++) {
        size_t even_idx = 2 * i;
        size_t odd_idx = even_idx + 1;

        int16_t old_signal = (int16_t)(buf[even_idx]) | (buf[odd_idx] << 8);
        int16_t new_signal = old_signal * gain;
        buf[odd_idx]  = (new_signal >> 8) & 0xFF;
        buf[even_idx] = new_signal & 0xFF;
    }

    return retval;
}

