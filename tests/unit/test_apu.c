#include "unity.h"

#include "Sound/APU.h"

void setUp(void) {}
void tearDown(void) {}

#define CYCLES_PER_SECOND 4194304

typedef struct Recording {
    int frames;
    int rising_edges;
    int peak_left;
    int peak_right;
} Recording;

// Runs the APU and measures the samples it puts out
static Recording record(Apu* apu, uint16_t* div, int cycles) {

    Recording r = {0};
    int previous = 0;

    for (int i = 0; i < cycles; i += 4) {
        *div = (uint16_t) (*div + 4);
        gb_apu_step(apu, *div, 4);

        for (int s = 0; s < apu->sample_frames; s++) {
            const int left = apu->samples[2 * s];
            const int right = apu->samples[2 * s + 1];
            r.rising_edges += previous <= 0 && left > 0;
            r.peak_left = left > r.peak_left ? left : r.peak_left;
            r.peak_right = right > r.peak_right ? right : r.peak_right;
            previous = left;
        }
        r.frames += apu->sample_frames;
        apu->sample_frames = 0;
    }
    return r;
}

// Full volume, everything on both sides
static void start_apu(Apu* apu) {
    gb_apu_initialize(apu);
    gb_apu_write(apu, 0xFF24, 0x77);
    gb_apu_write(apu, 0xFF25, 0xFF);
}

// 131072 / (2048 - 1750) = 440 Hz, 50% duty, constant volume 15
static void play_a4(Apu* apu, uint8_t control) {
    gb_apu_write(apu, 0xFF16, 0x80);
    gb_apu_write(apu, 0xFF17, 0xF0);
    gb_apu_write(apu, 0xFF18, 1750 & 0xFF);
    gb_apu_write(apu, 0xFF19, (uint8_t) (control | 1750 >> 8));
}

static void test_makes_48000_samples_per_second(void) {
    Apu apu;
    uint16_t div = 0;
    start_apu(&apu);
    TEST_ASSERT_INT_WITHIN(1, APU_SAMPLE_RATE, record(&apu, &div, CYCLES_PER_SECOND).frames);
}

static void test_is_silent_until_a_channel_is_triggered(void) {
    Apu apu;
    uint16_t div = 0;
    start_apu(&apu);
    TEST_ASSERT_EQUAL_INT(0, record(&apu, &div, CYCLES_PER_SECOND / 10).peak_left);
}

static void test_square_channel_plays_the_right_pitch(void) {
    Apu apu;
    uint16_t div = 0;
    start_apu(&apu);
    play_a4(&apu, 0x80);
    const Recording r = record(&apu, &div, CYCLES_PER_SECOND);
    TEST_ASSERT_INT_WITHIN(2, 440, r.rising_edges);
    TEST_ASSERT_GREATER_THAN_INT(1000, r.peak_left);
}

static void test_wave_channel_plays_the_right_pitch(void) {
    Apu apu;
    uint16_t div = 0;
    start_apu(&apu);
    for (uint16_t i = 0; i < 16; i++) {
        gb_apu_write(&apu, (uint16_t) (0xFF30 + i), i < 8 ? 0xFF : 0x00);
    }
    // 65536 / (2048 - 1899) = 440 Hz
    gb_apu_write(&apu, 0xFF1A, 0x80);
    gb_apu_write(&apu, 0xFF1C, 0x20);
    gb_apu_write(&apu, 0xFF1D, 1899 & 0xFF);
    gb_apu_write(&apu, 0xFF1E, 0x80 | 1899 >> 8);
    TEST_ASSERT_INT_WITHIN(2, 440, record(&apu, &div, CYCLES_PER_SECOND).rising_edges);
}

static void test_noise_channel_makes_sound(void) {
    Apu apu;
    uint16_t div = 0;
    start_apu(&apu);
    gb_apu_write(&apu, 0xFF21, 0xF0);
    gb_apu_write(&apu, 0xFF22, 0x33);
    gb_apu_write(&apu, 0xFF23, 0x80);
    TEST_ASSERT_GREATER_THAN_INT(1000, record(&apu, &div, CYCLES_PER_SECOND / 10).peak_left);
}

static void test_panning_selects_the_side(void) {
    Apu apu;
    uint16_t div = 0;
    start_apu(&apu);
    gb_apu_write(&apu, 0xFF25, 0x20);
    play_a4(&apu, 0x80);
    const Recording r = record(&apu, &div, CYCLES_PER_SECOND / 10);
    TEST_ASSERT_GREATER_THAN_INT(1000, r.peak_left);
    TEST_ASSERT_EQUAL_INT(0, r.peak_right);
}

static void test_length_counter_stops_the_channel(void) {
    Apu apu;
    uint16_t div = 0;
    start_apu(&apu);
    // The maximum length is 64 / 256 of a second
    play_a4(&apu, 0xC0);
    record(&apu, &div, CYCLES_PER_SECOND / 5);
    TEST_ASSERT_EQUAL_HEX8(0xF2, gb_apu_read(&apu, 0xFF26));
    record(&apu, &div, CYCLES_PER_SECOND / 10);
    TEST_ASSERT_EQUAL_HEX8(0xF0, gb_apu_read(&apu, 0xFF26));
}

static void test_envelope_fades_out(void) {
    Apu apu;
    uint16_t div = 0;
    start_apu(&apu);
    play_a4(&apu, 0x00);
    // From 15 to 0 in 15 / 64 of a second
    gb_apu_write(&apu, 0xFF17, 0xF1);
    gb_apu_write(&apu, 0xFF19, 0x80 | 1750 >> 8);
    record(&apu, &div, CYCLES_PER_SECOND / 10);
    TEST_ASSERT_INT_WITHIN(1, 9, apu.channels[Channel_Square_2].volume);
    record(&apu, &div, CYCLES_PER_SECOND / 5);
    TEST_ASSERT_EQUAL_INT(0, apu.channels[Channel_Square_2].volume);
}

static void test_sweep_overflow_stops_the_channel(void) {
    Apu apu;
    uint16_t div = 0;
    start_apu(&apu);
    gb_apu_write(&apu, 0xFF10, 0x11);
    gb_apu_write(&apu, 0xFF12, 0xF0);
    gb_apu_write(&apu, 0xFF13, 0x00);
    gb_apu_write(&apu, 0xFF14, 0x84);
    TEST_ASSERT_EQUAL_HEX8(0xF1, gb_apu_read(&apu, 0xFF26));
    record(&apu, &div, CYCLES_PER_SECOND / 10);
    TEST_ASSERT_EQUAL_HEX8(0xF0, gb_apu_read(&apu, 0xFF26));
}

static void test_power_off_clears_registers_but_not_wave_ram(void) {
    Apu apu;
    start_apu(&apu);
    gb_apu_write(&apu, 0xFF30, 0x12);
    play_a4(&apu, 0x80);
    gb_apu_write(&apu, 0xFF26, 0x00);
    gb_apu_write(&apu, 0xFF24, 0x77);
    TEST_ASSERT_EQUAL_HEX8(0x70, gb_apu_read(&apu, 0xFF26));
    TEST_ASSERT_EQUAL_HEX8(0x00, gb_apu_read(&apu, 0xFF17));
    TEST_ASSERT_EQUAL_HEX8(0x00, gb_apu_read(&apu, 0xFF24));
    TEST_ASSERT_EQUAL_HEX8(0x12, gb_apu_read(&apu, 0xFF30));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_makes_48000_samples_per_second);
    RUN_TEST(test_is_silent_until_a_channel_is_triggered);
    RUN_TEST(test_square_channel_plays_the_right_pitch);
    RUN_TEST(test_wave_channel_plays_the_right_pitch);
    RUN_TEST(test_noise_channel_makes_sound);
    RUN_TEST(test_panning_selects_the_side);
    RUN_TEST(test_length_counter_stops_the_channel);
    RUN_TEST(test_envelope_fades_out);
    RUN_TEST(test_sweep_overflow_stops_the_channel);
    RUN_TEST(test_power_off_clears_registers_but_not_wave_ram);
    return UNITY_END();
}
