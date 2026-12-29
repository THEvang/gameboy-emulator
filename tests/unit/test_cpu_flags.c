#include "unity.h"

#include "Cpu/Cpu.h"
#include "Cpu/Operations.h"
#include "Cpu/CBOperations.h"

void setUp(void) {}
void tearDown(void) {}

#define Z Flag_Zero
#define N Flag_Sub
#define H Flag_Half_Carry
#define C Flag_Carry

static Cpu cpu_with(uint8_t a, uint8_t f) {
    Cpu cpu = {0};
    gb_cpu_set_initial_state(&cpu);
    cpu.registers[Register_A] = a;
    cpu.registers[Register_F] = f;
    return cpu;
}

/* ---- test_flag / set_flag / clear_flag ---- */

static void test_flag_bits_match_hardware_layout(void) {
    TEST_ASSERT_EQUAL_HEX8(0x80, Flag_Zero);
    TEST_ASSERT_EQUAL_HEX8(0x40, Flag_Sub);
    TEST_ASSERT_EQUAL_HEX8(0x20, Flag_Half_Carry);
    TEST_ASSERT_EQUAL_HEX8(0x10, Flag_Carry);
}

static void test_set_flag_sets_only_that_bit(void) {
    uint8_t f = 0x00;
    set_flag(&f, Flag_Carry);
    TEST_ASSERT_EQUAL_HEX8(0x10, f);
    set_flag(&f, Flag_Zero);
    TEST_ASSERT_EQUAL_HEX8(0x90, f);
    set_flag(&f, Flag_Zero);
    TEST_ASSERT_EQUAL_HEX8(0x90, f);
}

static void test_clear_flag_clears_only_that_bit(void) {
    uint8_t f = 0xF0;
    clear_flag(&f, Flag_Sub);
    TEST_ASSERT_EQUAL_HEX8(0xB0, f);
    clear_flag(&f, Flag_Sub);
    TEST_ASSERT_EQUAL_HEX8(0xB0, f);
    clear_flag(&f, Flag_Half_Carry);
    TEST_ASSERT_EQUAL_HEX8(0x90, f);
}

static void test_test_flag_reads_each_bit(void) {
    TEST_ASSERT_TRUE(test_flag(0x80, Flag_Zero));
    TEST_ASSERT_FALSE(test_flag(0x7F, Flag_Zero));
    TEST_ASSERT_TRUE(test_flag(0x40, Flag_Sub));
    TEST_ASSERT_TRUE(test_flag(0x20, Flag_Half_Carry));
    TEST_ASSERT_TRUE(test_flag(0x10, Flag_Carry));
    TEST_ASSERT_FALSE(test_flag(0x00, Flag_Carry));
}

/* ---- 8-bit ALU ---- */

static void test_add_sets_half_carry_from_bit_3(void) {
    Cpu cpu = cpu_with(0x0F, N | C);
    gb_add(0x01, &cpu);
    TEST_ASSERT_EQUAL_HEX8(0x10, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(H, cpu.registers[Register_F]);
}

static void test_add_overflow_sets_zero_half_carry_and_carry(void) {
    Cpu cpu = cpu_with(0xFF, 0x00);
    gb_add(0x01, &cpu);
    TEST_ASSERT_EQUAL_HEX8(0x00, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(Z | H | C, cpu.registers[Register_F]);
}

static void test_add_carry_without_half_carry(void) {
    Cpu cpu = cpu_with(0xF0, Z);
    gb_add(0x20, &cpu);
    TEST_ASSERT_EQUAL_HEX8(0x10, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(C, cpu.registers[Register_F]);
}

static void test_adc_adds_carry_in(void) {
    Cpu cpu = cpu_with(0x0E, C);
    gb_adc(0x01, &cpu);
    TEST_ASSERT_EQUAL_HEX8(0x10, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(H, cpu.registers[Register_F]);
}

static void test_adc_carry_in_wraps_to_zero(void) {
    Cpu cpu = cpu_with(0xFF, C);
    gb_adc(0x00, &cpu);
    TEST_ASSERT_EQUAL_HEX8(0x00, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(Z | H | C, cpu.registers[Register_F]);
}

static void test_sub_equal_values_sets_zero_and_sub(void) {
    Cpu cpu = cpu_with(0x3E, 0x00);
    gb_sub(0x3E, &cpu);
    TEST_ASSERT_EQUAL_HEX8(0x00, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(Z | N, cpu.registers[Register_F]);
}

static void test_sub_borrow_sets_half_carry_and_carry(void) {
    Cpu cpu = cpu_with(0x00, 0x00);
    gb_sub(0x01, &cpu);
    TEST_ASSERT_EQUAL_HEX8(0xFF, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(N | H | C, cpu.registers[Register_F]);
}

static void test_sbc_subtracts_carry_in(void) {
    Cpu cpu = cpu_with(0x10, C);
    gb_sbc(0x0F, &cpu);
    TEST_ASSERT_EQUAL_HEX8(0x00, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(Z | N | H, cpu.registers[Register_F]);
}

static void test_cp_sets_flags_without_changing_a(void) {
    Cpu cpu = cpu_with(0x3C, 0x00);
    gb_cp(cpu.registers[Register_A], 0x40, &cpu.registers[Register_F]);
    TEST_ASSERT_EQUAL_HEX8(0x3C, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(N | C, cpu.registers[Register_F]);

    gb_cp(cpu.registers[Register_A], 0x3C, &cpu.registers[Register_F]);
    TEST_ASSERT_EQUAL_HEX8(Z | N, cpu.registers[Register_F]);

    gb_cp(cpu.registers[Register_A], 0x2F, &cpu.registers[Register_F]);
    TEST_ASSERT_EQUAL_HEX8(N | H, cpu.registers[Register_F]);
}

static void test_and_always_sets_half_carry(void) {
    Cpu cpu = cpu_with(0x5A, N | C);
    gb_and(0x3F, &cpu);
    TEST_ASSERT_EQUAL_HEX8(0x1A, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(H, cpu.registers[Register_F]);

    gb_and(0x00, &cpu);
    TEST_ASSERT_EQUAL_HEX8(Z | H, cpu.registers[Register_F]);
}

static void test_or_clears_all_but_zero(void) {
    Cpu cpu = cpu_with(0x00, N | H | C);
    gb_or(0x00, &cpu);
    TEST_ASSERT_EQUAL_HEX8(Z, cpu.registers[Register_F]);

    gb_or(0x5A, &cpu);
    TEST_ASSERT_EQUAL_HEX8(0x5A, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(0x00, cpu.registers[Register_F]);
}

static void test_xor_a_with_itself_zeroes_a(void) {
    Cpu cpu = cpu_with(0xFF, N | H | C);
    gb_xor(cpu.registers[Register_A], &cpu);
    TEST_ASSERT_EQUAL_HEX8(0x00, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(Z, cpu.registers[Register_F]);
}

/* ---- INC / DEC keep carry ---- */

static void test_inc_r_wraps_and_preserves_carry(void) {
    uint8_t r = 0xFF;
    uint8_t f = C | N;
    gb_inc_r(&r, &f);
    TEST_ASSERT_EQUAL_HEX8(0x00, r);
    TEST_ASSERT_EQUAL_HEX8(Z | H | C, f);
}

static void test_inc_r_half_carry_from_low_nibble(void) {
    uint8_t r = 0x0F;
    uint8_t f = 0x00;
    gb_inc_r(&r, &f);
    TEST_ASSERT_EQUAL_HEX8(0x10, r);
    TEST_ASSERT_EQUAL_HEX8(H, f);
}

static void test_dec_r_to_zero_preserves_carry(void) {
    uint8_t r = 0x01;
    uint8_t f = C;
    gb_dec_r(&r, &f);
    TEST_ASSERT_EQUAL_HEX8(0x00, r);
    TEST_ASSERT_EQUAL_HEX8(Z | N | C, f);
}

static void test_dec_r_half_borrow(void) {
    uint8_t r = 0x10;
    uint8_t f = 0x00;
    gb_dec_r(&r, &f);
    TEST_ASSERT_EQUAL_HEX8(0x0F, r);
    TEST_ASSERT_EQUAL_HEX8(N | H, f);
}

/* ---- 16-bit ADD HL ---- */

static void test_add_hl_half_carry_from_bit_11_and_keeps_zero(void) {
    Cpu cpu = cpu_with(0x00, Z | N);
    cpu.registers[Register_H] = 0x0F;
    cpu.registers[Register_L] = 0xFF;
    gb_add_hl(0x0001, &cpu);
    TEST_ASSERT_EQUAL_HEX16(0x1000, read_register_pair(cpu, Register_H, Register_L));
    TEST_ASSERT_EQUAL_HEX8(Z | H, cpu.registers[Register_F]);
}

static void test_add_hl_carry_from_bit_15(void) {
    Cpu cpu = cpu_with(0x00, 0x00);
    cpu.registers[Register_H] = 0x80;
    cpu.registers[Register_L] = 0x00;
    gb_add_hl(0x8000, &cpu);
    TEST_ASSERT_EQUAL_HEX16(0x0000, read_register_pair(cpu, Register_H, Register_L));
    TEST_ASSERT_EQUAL_HEX8(C, cpu.registers[Register_F]);
}

/* ---- Flag instructions ---- */

static void test_scf_sets_carry_keeps_zero(void) {
    uint8_t f = Z | N | H;
    gb_scf(&f);
    TEST_ASSERT_EQUAL_HEX8(Z | C, f);
}

static void test_ccf_toggles_carry_keeps_zero(void) {
    uint8_t f = Z | N | H | C;
    gb_ccf(&f);
    TEST_ASSERT_EQUAL_HEX8(Z, f);
    gb_ccf(&f);
    TEST_ASSERT_EQUAL_HEX8(Z | C, f);
}

static void test_cpl_inverts_a_and_sets_sub_and_half_carry(void) {
    Cpu cpu = cpu_with(0x35, Z | C);
    gb_cpl(&cpu.registers[Register_A], &cpu.registers[Register_F]);
    TEST_ASSERT_EQUAL_HEX8(0xCA, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(Z | N | H | C, cpu.registers[Register_F]);
}

/* ---- DAA ---- */

static void test_daa_after_bcd_add(void) {
    /* 0x45 + 0x38 = 0x7D, adjusted to BCD 83 */
    Cpu cpu = cpu_with(0x45, 0x00);
    gb_add(0x38, &cpu);
    gb_daa(&cpu);
    TEST_ASSERT_EQUAL_HEX8(0x83, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(0x00, cpu.registers[Register_F]);
}

static void test_daa_after_bcd_add_with_carry_out(void) {
    /* 99 + 01 = 100 in BCD: A = 00 with carry */
    Cpu cpu = cpu_with(0x99, 0x00);
    gb_add(0x01, &cpu);
    gb_daa(&cpu);
    TEST_ASSERT_EQUAL_HEX8(0x00, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(Z | C, cpu.registers[Register_F]);
}

static void test_daa_after_bcd_sub(void) {
    /* 0x83 - 0x38 = 0x4B, adjusted to BCD 45 */
    Cpu cpu = cpu_with(0x83, 0x00);
    gb_sub(0x38, &cpu);
    gb_daa(&cpu);
    TEST_ASSERT_EQUAL_HEX8(0x45, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(N, cpu.registers[Register_F]);
}

/* ---- CB-prefixed ---- */

static void test_rlc_moves_bit_7_into_carry_and_bit_0(void) {
    uint8_t r = 0x85;
    uint8_t f = N | H;
    gb_rlc(&r, &f);
    TEST_ASSERT_EQUAL_HEX8(0x0B, r);
    TEST_ASSERT_EQUAL_HEX8(C, f);
}

static void test_swap_exchanges_nibbles_and_clears_carry(void) {
    uint8_t r = 0xF1;
    uint8_t f = N | H | C;
    gb_swap(&r, &f);
    TEST_ASSERT_EQUAL_HEX8(0x1F, r);
    TEST_ASSERT_EQUAL_HEX8(0x00, f);

    r = 0x00;
    gb_swap(&r, &f);
    TEST_ASSERT_EQUAL_HEX8(Z, f);
}

static void test_bit_sets_zero_when_bit_clear_and_keeps_carry(void) {
    uint8_t f = N | C;
    gb_bit(0x7F, 7, &f);
    TEST_ASSERT_EQUAL_HEX8(Z | H | C, f);

    gb_bit(0x80, 7, &f);
    TEST_ASSERT_EQUAL_HEX8(H | C, f);
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_flag_bits_match_hardware_layout);
    RUN_TEST(test_set_flag_sets_only_that_bit);
    RUN_TEST(test_clear_flag_clears_only_that_bit);
    RUN_TEST(test_test_flag_reads_each_bit);

    RUN_TEST(test_add_sets_half_carry_from_bit_3);
    RUN_TEST(test_add_overflow_sets_zero_half_carry_and_carry);
    RUN_TEST(test_add_carry_without_half_carry);
    RUN_TEST(test_adc_adds_carry_in);
    RUN_TEST(test_adc_carry_in_wraps_to_zero);
    RUN_TEST(test_sub_equal_values_sets_zero_and_sub);
    RUN_TEST(test_sub_borrow_sets_half_carry_and_carry);
    RUN_TEST(test_sbc_subtracts_carry_in);
    RUN_TEST(test_cp_sets_flags_without_changing_a);
    RUN_TEST(test_and_always_sets_half_carry);
    RUN_TEST(test_or_clears_all_but_zero);
    RUN_TEST(test_xor_a_with_itself_zeroes_a);

    RUN_TEST(test_inc_r_wraps_and_preserves_carry);
    RUN_TEST(test_inc_r_half_carry_from_low_nibble);
    RUN_TEST(test_dec_r_to_zero_preserves_carry);
    RUN_TEST(test_dec_r_half_borrow);

    RUN_TEST(test_add_hl_half_carry_from_bit_11_and_keeps_zero);
    RUN_TEST(test_add_hl_carry_from_bit_15);

    RUN_TEST(test_scf_sets_carry_keeps_zero);
    RUN_TEST(test_ccf_toggles_carry_keeps_zero);
    RUN_TEST(test_cpl_inverts_a_and_sets_sub_and_half_carry);

    RUN_TEST(test_daa_after_bcd_add);
    RUN_TEST(test_daa_after_bcd_add_with_carry_out);
    RUN_TEST(test_daa_after_bcd_sub);

    RUN_TEST(test_rlc_moves_bit_7_into_carry_and_bit_0);
    RUN_TEST(test_swap_exchanges_nibbles_and_clears_carry);
    RUN_TEST(test_bit_sets_zero_when_bit_clear_and_keeps_carry);

    return UNITY_END();
}
