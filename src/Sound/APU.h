#pragma once

#include <stdbool.h>
#include <stdint.h>

#define APU_SAMPLE_RATE 48000
#define APU_BUFFER_FRAMES 1024

#define APU_REGISTERS_START 0xFF10
#define APU_REGISTERS_END 0xFF3F

typedef enum ApuChannelIndex {
    Channel_Square_1,
    Channel_Square_2,
    Channel_Wave,
    Channel_Noise,
    Channel_Count
} ApuChannelIndex;

typedef struct ApuChannel {
    bool enabled;
    int length;
    // Cycles until the waveform advances one step
    int timer;
    // Step in the duty cycle or in wave ram
    int position;
    int volume;
    int envelope_timer;
} ApuChannel;

typedef struct ApuSweep {
    bool enabled;
    // Set when a frequency has been calculated by subtraction since the last trigger
    bool has_subtracted;
    int timer;
    int frequency;
} ApuSweep;

typedef struct Apu {
    // Raw values of 0xFF10 - 0xFF3F, including wave ram
    uint8_t registers[APU_REGISTERS_END - APU_REGISTERS_START + 1];
    bool powered;

    ApuChannel channels[Channel_Count];
    ApuSweep sweep;
    uint8_t wave_sample;
    uint16_t noise_shift_register;

    // The step (0-7) of the 512 Hz frame sequencer that runs next
    int sequencer_step;
    bool previous_div_bit;

    // Output is averaged between samples, then high pass filtered
    float mix_left;
    float mix_right;
    int mix_count;
    int sample_timer;
    float filter_left;
    float filter_right;

    // Interleaved left/right samples. The frontend empties it by setting
    // sample_frames to 0. Samples are dropped while it is full.
    int16_t samples[APU_BUFFER_FRAMES * 2];
    int sample_frames;
} Apu;

void gb_apu_initialize(Apu* apu);
void gb_apu_step(Apu* apu, uint16_t div_register, int cycles);
uint8_t gb_apu_read(const Apu* apu, uint16_t address);
void gb_apu_write(Apu* apu, uint16_t address, uint8_t data);
