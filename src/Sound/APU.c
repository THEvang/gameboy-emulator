#include "APU.h"

#include "Utilities/BitOperations.h"

#include <string.h>

#define CPU_FREQUENCY 4194304
#define CYCLES_PER_STEP 4
#define MAX_FREQUENCY 2047

// Each channel has five registers, NRx0 - NRx4
#define REGISTERS_PER_CHANNEL 5

// Offsets from APU_REGISTERS_START
#define NR10 0x00
#define NR30 0x0A
#define NR32 0x0C
#define NR43 0x12
#define NR50 0x14
#define NR51 0x15
#define NR52 0x16
#define WAVE_RAM 0x20

// Falling edges of this DIV bit clock the frame sequencer at 512 Hz
#define SEQUENCER_DIV_BIT 12

// How much of the DC offset is left after one sample, as in the output capacitor
// of the DMG: 0.999958 ^ (CPU_FREQUENCY / APU_SAMPLE_RATE)
#define HIGH_PASS_FACTOR 0.99634f

static uint8_t channel_register(const Apu* apu, int channel, int n) {
    return apu->registers[channel * REGISTERS_PER_CHANNEL + n];
}

static int channel_frequency(const Apu* apu, int channel) {
    return channel_register(apu, channel, 3) | (channel_register(apu, channel, 4) & 0x07) << 8;
}

static int max_length(int channel) {
    return channel == Channel_Wave ? 256 : 64;
}

static bool dac_enabled(const Apu* apu, int channel) {

    if (channel == Channel_Wave) {
        return (apu->registers[NR30] & 0x80) != 0;
    }
    return (channel_register(apu, channel, 2) & 0xF8) != 0;
}

// Cycles between each step of the waveform
static int waveform_period(const Apu* apu, int channel) {

    if (channel == Channel_Noise) {
        const int divisor = apu->registers[NR43] & 0x07;
        const int shift = apu->registers[NR43] >> 4;
        return (divisor == 0 ? 8 : divisor * 16) << shift;
    }

    const int cycles = channel == Channel_Wave ? 2 : 4;
    return (MAX_FREQUENCY + 1 - channel_frequency(apu, channel)) * cycles;
}

/* ---- Frame sequencer: length, envelope and sweep ---- */

static void clock_length(Apu* apu, int channel) {

    ApuChannel* c = &apu->channels[channel];
    const bool length_enabled = (channel_register(apu, channel, 4) & 0x40) != 0;

    if (length_enabled && c->length > 0) {
        c->length--;
        if (c->length == 0) {
            c->enabled = false;
        }
    }
}

// A period of 0 makes the envelope and sweep timers count to 8
static int timer_reload(int period) {
    return period == 0 ? 8 : period;
}

static void clock_envelope(Apu* apu, int channel) {

    ApuChannel* c = &apu->channels[channel];
    const uint8_t envelope = channel_register(apu, channel, 2);
    const int period = envelope & 0x07;

    c->envelope_timer--;
    if (c->envelope_timer > 0) {
        return;
    }
    c->envelope_timer = timer_reload(period);

    if (period == 0) {
        return;
    }
    if ((envelope & 0x08) && c->volume < 15) {
        c->volume++;
    } else if (!(envelope & 0x08) && c->volume > 0) {
        c->volume--;
    }
}

static int sweep_period(const Apu* apu) {
    return (apu->registers[NR10] >> 4) & 0x07;
}

static int sweep_shift(const Apu* apu) {
    return apu->registers[NR10] & 0x07;
}

// Calculates the next frequency, and disables the channel if it is too high
static int next_sweep_frequency(Apu* apu) {

    const int change = apu->sweep.frequency >> sweep_shift(apu);
    if (apu->registers[NR10] & 0x08) {
        apu->sweep.has_subtracted = true;
        return apu->sweep.frequency - change;
    }

    const int frequency = apu->sweep.frequency + change;
    if (frequency > MAX_FREQUENCY) {
        apu->channels[Channel_Square_1].enabled = false;
    }
    return frequency;
}

static void clock_sweep(Apu* apu) {

    apu->sweep.timer--;
    if (apu->sweep.timer > 0) {
        return;
    }
    apu->sweep.timer = timer_reload(sweep_period(apu));

    if (!apu->sweep.enabled || sweep_period(apu) == 0) {
        return;
    }

    const int frequency = next_sweep_frequency(apu);
    if (frequency <= MAX_FREQUENCY && sweep_shift(apu) != 0) {
        apu->sweep.frequency = frequency;
        apu->registers[NR10 + 3] = (uint8_t) (frequency & 0xFF);
        apu->registers[NR10 + 4] = (uint8_t) ((apu->registers[NR10 + 4] & 0xF8) | (frequency >> 8));
        next_sweep_frequency(apu);
    }
}

static void clock_sequencer(Apu* apu) {

    if (apu->sequencer_step % 2 == 0) {
        for (int i = 0; i < Channel_Count; i++) {
            clock_length(apu, i);
        }
    }
    if (apu->sequencer_step == 2 || apu->sequencer_step == 6) {
        clock_sweep(apu);
    }
    if (apu->sequencer_step == 7) {
        clock_envelope(apu, Channel_Square_1);
        clock_envelope(apu, Channel_Square_2);
        clock_envelope(apu, Channel_Noise);
    }

    apu->sequencer_step = (apu->sequencer_step + 1) % 8;
}

/* ---- Waveforms and mixing ---- */

static void advance_waveform(Apu* apu, int channel) {

    ApuChannel* c = &apu->channels[channel];

    if (channel == Channel_Noise) {
        const uint16_t shifted = apu->noise_shift_register >> 1;
        const uint16_t bit = (apu->noise_shift_register ^ shifted) & 1;
        apu->noise_shift_register = (uint16_t) (shifted | bit << 14);

        // Short mode repeats after 127 steps, which sounds more like a tone
        if (apu->registers[NR43] & 0x08) {
            apu->noise_shift_register = (uint16_t) ((apu->noise_shift_register & ~(1 << 6)) | bit << 6);
        }
    } else if (channel == Channel_Wave) {
        c->position = (c->position + 1) % 32;
        const uint8_t samples = apu->registers[WAVE_RAM + c->position / 2];
        apu->wave_sample = c->position % 2 == 0 ? samples >> 4 : samples & 0x0F;
    } else {
        c->position = (c->position + 1) % 8;
    }
}

// The digital output of a channel, from 0 to 15
static int channel_output(const Apu* apu, int channel) {

    const uint8_t duty_cycles[] = {0x01, 0x81, 0x87, 0x7E};
    const ApuChannel* c = &apu->channels[channel];

    if (!c->enabled) {
        return 0;
    }

    if (channel == Channel_Noise) {
        return (apu->noise_shift_register & 1) ? 0 : c->volume;
    }
    if (channel == Channel_Wave) {
        const int level = (apu->registers[NR32] >> 5) & 0x03;
        return level == 0 ? 0 : apu->wave_sample >> (level - 1);
    }

    const uint8_t duty = duty_cycles[channel_register(apu, channel, 1) >> 6];
    return (duty >> (7 - c->position)) & 1 ? c->volume : 0;
}

static void mix_channels(Apu* apu) {

    const uint8_t panning = apu->registers[NR51];
    int left = 0;
    int right = 0;

    for (int i = 0; i < Channel_Count; i++) {
        if (!dac_enabled(apu, i)) {
            continue;
        }
        // The DAC turns 0 to 15 into a signal centered around 0
        const int output = 2 * channel_output(apu, i) - 15;
        left += (panning >> (4 + i)) & 1 ? output : 0;
        right += (panning >> i) & 1 ? output : 0;
    }

    left *= ((apu->registers[NR50] >> 4) & 0x07) + 1;
    right *= (apu->registers[NR50] & 0x07) + 1;

    apu->mix_left += (float) left;
    apu->mix_right += (float) right;
    apu->mix_count++;
}

static int16_t high_pass(float input, float* filter) {

    const float output = input - *filter;
    *filter = input - output * HIGH_PASS_FACTOR;

    if (output > 1.0f) {
        return INT16_MAX;
    }
    if (output < -1.0f) {
        return -INT16_MAX;
    }
    return (int16_t) (output * (float) INT16_MAX);
}

static void output_sample(Apu* apu) {

    // Four channels of +-15 at a master volume of 8 is the loudest possible mix.
    // It is halved, because the filter can shift the signal by its full height.
    const float scale = 1.0f / (float) (4 * 15 * 8 * 2 * apu->mix_count);
    const int16_t left = high_pass(apu->mix_left * scale, &apu->filter_left);
    const int16_t right = high_pass(apu->mix_right * scale, &apu->filter_right);

    apu->mix_left = 0;
    apu->mix_right = 0;
    apu->mix_count = 0;

    if (apu->sample_frames < APU_BUFFER_FRAMES) {
        apu->samples[2 * apu->sample_frames] = left;
        apu->samples[2 * apu->sample_frames + 1] = right;
        apu->sample_frames++;
    }
}

void gb_apu_step(Apu* apu, uint16_t div_register, int cycles) {

    const bool div_bit = test_bit_16bit(div_register, SEQUENCER_DIV_BIT);
    if (apu->previous_div_bit && !div_bit && apu->powered) {
        clock_sequencer(apu);
    }
    apu->previous_div_bit = div_bit;

    for (; cycles > 0; cycles -= CYCLES_PER_STEP) {

        for (int i = 0; i < Channel_Count; i++) {
            ApuChannel* c = &apu->channels[i];
            if (!c->enabled) {
                continue;
            }
            c->timer -= CYCLES_PER_STEP;
            while (c->timer <= 0) {
                c->timer += waveform_period(apu, i);
                advance_waveform(apu, i);
            }
        }

        mix_channels(apu);

        apu->sample_timer += CYCLES_PER_STEP * APU_SAMPLE_RATE;
        if (apu->sample_timer >= CPU_FREQUENCY) {
            apu->sample_timer -= CPU_FREQUENCY;
            output_sample(apu);
        }
    }
}

/* ---- Registers ---- */

static void trigger(Apu* apu, int channel) {

    ApuChannel* c = &apu->channels[channel];
    const uint8_t envelope = channel_register(apu, channel, 2);

    c->enabled = dac_enabled(apu, channel);
    c->timer = waveform_period(apu, channel);
    c->volume = envelope >> 4;
    c->envelope_timer = timer_reload(envelope & 0x07);

    if (channel == Channel_Wave) {
        c->position = 0;
    } else if (channel == Channel_Noise) {
        apu->noise_shift_register = 0x7FFF;
    } else if (channel == Channel_Square_1) {
        apu->sweep.frequency = channel_frequency(apu, channel);
        apu->sweep.timer = timer_reload(sweep_period(apu));
        apu->sweep.enabled = sweep_period(apu) != 0 || sweep_shift(apu) != 0;
        apu->sweep.has_subtracted = false;
        if (sweep_shift(apu) != 0) {
            next_sweep_frequency(apu);
        }
    }
}

// Handles NRx4, which starts the channel and turns its length counter on and off
static void write_control(Apu* apu, int channel, uint8_t data) {

    ApuChannel* c = &apu->channels[channel];
    uint8_t* control = &apu->registers[channel * REGISTERS_PER_CHANNEL + 4];

    const bool length_was_enabled = (*control & 0x40) != 0;
    const bool length_enabled = (data & 0x40) != 0;
    const bool should_trigger = (data & 0x80) != 0;
    // The length counter gets an extra clock if the next sequencer step doesn't clock it
    const bool extra_clock = length_enabled && apu->sequencer_step % 2 == 1;

    *control = data;

    if (extra_clock && !length_was_enabled && c->length > 0) {
        c->length--;
        if (c->length == 0 && !should_trigger) {
            c->enabled = false;
        }
    }

    if (should_trigger) {
        if (c->length == 0) {
            c->length = max_length(channel) - (extra_clock ? 1 : 0);
        }
        trigger(apu, channel);
    }
}

static void write_length(Apu* apu, int channel, uint8_t data) {
    apu->channels[channel].length = max_length(channel) - (data & (max_length(channel) - 1));
}

static void write_power(Apu* apu, bool powered) {

    if (apu->powered && !powered) {
        memset(apu->registers, 0, NR52);
        for (int i = 0; i < Channel_Count; i++) {
            apu->channels[i].enabled = false;
        }
    } else if (!apu->powered && powered) {
        apu->sequencer_step = 0;
        apu->channels[Channel_Square_1].position = 0;
        apu->channels[Channel_Square_2].position = 0;
        apu->wave_sample = 0;
    }
    apu->powered = powered;
}

void gb_apu_initialize(Apu* apu) {
    memset(apu, 0, sizeof(*apu));
    apu->powered = true;
}

uint8_t gb_apu_read(const Apu* apu, uint16_t address) {

    // Bits that can't be read back are always 1
    const uint8_t unreadable_bits[NR52] = {
        0x80, 0x3F, 0x00, 0xFF, 0xBF,
        0xFF, 0x3F, 0x00, 0xFF, 0xBF,
        0x7F, 0xFF, 0x9F, 0xFF, 0xBF,
        0xFF, 0xFF, 0x00, 0x00, 0xBF,
        0x00, 0x00
    };
    const int offset = address - APU_REGISTERS_START;

    if (offset >= WAVE_RAM) {
        return apu->channels[Channel_Wave].enabled ? 0xFF : apu->registers[offset];
    }
    if (offset > NR52) {
        return 0xFF;
    }
    if (offset == NR52) {
        int status = apu->powered ? 0xF0 : 0x70;
        for (int i = 0; i < Channel_Count; i++) {
            status |= apu->channels[i].enabled ? 1 << i : 0;
        }
        return (uint8_t) status;
    }
    return apu->registers[offset] | unreadable_bits[offset];
}

void gb_apu_write(Apu* apu, uint16_t address, uint8_t data) {

    const int offset = address - APU_REGISTERS_START;

    if (offset >= WAVE_RAM) {
        if (!apu->channels[Channel_Wave].enabled) {
            apu->registers[offset] = data;
        }
        return;
    }
    if (offset == NR52) {
        write_power(apu, (data & 0x80) != 0);
        return;
    }
    if (offset > NR52) {
        return;
    }

    const int channel = offset / REGISTERS_PER_CHANNEL;
    const int n = offset % REGISTERS_PER_CHANNEL;
    const bool is_length = channel < Channel_Count && n == 1;

    // Only the length counters can be written while the power is off
    if (is_length) {
        write_length(apu, channel, data);
    }
    if (!apu->powered) {
        return;
    }

    if (channel < Channel_Count && n == 4) {
        write_control(apu, channel, data);
        return;
    }

    apu->registers[offset] = data;

    // Turning off subtraction after it has been used disables the channel
    if (offset == NR10 && !(data & 0x08) && apu->sweep.has_subtracted) {
        apu->channels[Channel_Square_1].enabled = false;
    }
    if (channel < Channel_Count && !dac_enabled(apu, channel)) {
        apu->channels[channel].enabled = false;
    }
}
