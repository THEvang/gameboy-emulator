#include "unity.h"

#include "Cpu/Cpu.h"

void setUp(void) {}
void tearDown(void) {}

static Cpu initial_cpu(void) {
    Cpu cpu = {0};
    gb_cpu_set_initial_state(&cpu);
    return cpu;
}

static void test_initial_state_matches_dmg_boot_rom_exit(void) {
    Cpu cpu = initial_cpu();
    TEST_ASSERT_EQUAL_HEX16(0xFFFE, cpu.stack_ptr);
    TEST_ASSERT_EQUAL_HEX16(0x0100, cpu.program_counter);

    TEST_ASSERT_EQUAL_HEX8(0x01, cpu.registers[Register_A]);
    TEST_ASSERT_EQUAL_HEX8(0xB0, cpu.registers[Register_F]);
    TEST_ASSERT_EQUAL_HEX8(0x00, cpu.registers[Register_B]);
    TEST_ASSERT_EQUAL_HEX8(0x13, cpu.registers[Register_C]);
    TEST_ASSERT_EQUAL_HEX8(0x00, cpu.registers[Register_D]);
    TEST_ASSERT_EQUAL_HEX8(0xD8, cpu.registers[Register_E]);
    TEST_ASSERT_EQUAL_HEX8(0x01, cpu.registers[Register_H]);
    TEST_ASSERT_EQUAL_HEX8(0x4D, cpu.registers[Register_L]);
}

static void test_initial_state_clears_interrupt_and_halt_state(void) {
    Cpu cpu = initial_cpu();
    TEST_ASSERT_FALSE(cpu.interrupts_enabled);
    TEST_ASSERT_FALSE(cpu.should_enable_interrupts);
    TEST_ASSERT_FALSE(cpu.should_disable_interrupts);
    TEST_ASSERT_FALSE(cpu.should_stop);
    TEST_ASSERT_FALSE(cpu.is_halted);
    TEST_ASSERT_FALSE(cpu.halt_bug_triggered);
}

static void test_initial_state_overwrites_previous_state(void) {
    Cpu cpu = initial_cpu();
    cpu.stack_ptr = 0x1234;
    cpu.program_counter = 0xC000;
    cpu.is_halted = true;
    cpu.registers[Register_A] = 0xFF;

    gb_cpu_set_initial_state(&cpu);

    TEST_ASSERT_EQUAL_HEX16(0xFFFE, cpu.stack_ptr);
    TEST_ASSERT_EQUAL_HEX16(0x0100, cpu.program_counter);
    TEST_ASSERT_FALSE(cpu.is_halted);
    TEST_ASSERT_EQUAL_HEX8(0x01, cpu.registers[Register_A]);
}

static void test_initial_flags_are_zero_half_carry_and_carry(void) {
    Cpu cpu = initial_cpu();
    const uint8_t f = cpu.registers[Register_F];
    TEST_ASSERT_TRUE(test_flag(f, Flag_Zero));
    TEST_ASSERT_FALSE(test_flag(f, Flag_Sub));
    TEST_ASSERT_TRUE(test_flag(f, Flag_Half_Carry));
    TEST_ASSERT_TRUE(test_flag(f, Flag_Carry));
}

static void test_read_register_pair_initial_values(void) {
    Cpu cpu = initial_cpu();
    TEST_ASSERT_EQUAL_HEX16(0x01B0, read_register_pair(cpu, Register_A, Register_F));
    TEST_ASSERT_EQUAL_HEX16(0x0013, read_register_pair(cpu, Register_B, Register_C));
    TEST_ASSERT_EQUAL_HEX16(0x00D8, read_register_pair(cpu, Register_D, Register_E));
    TEST_ASSERT_EQUAL_HEX16(0x014D, read_register_pair(cpu, Register_H, Register_L));
}

static void test_read_register_pair_puts_first_register_in_high_byte(void) {
    Cpu cpu = initial_cpu();
    cpu.registers[Register_H] = 0xAB;
    cpu.registers[Register_L] = 0xCD;

    TEST_ASSERT_EQUAL_HEX16(0xABCD, read_register_pair(cpu, Register_H, Register_L));
    TEST_ASSERT_EQUAL_HEX16(0xCDAB, read_register_pair(cpu, Register_L, Register_H));
}

static void test_read_register_pair_extremes(void) {
    Cpu cpu = initial_cpu();
    cpu.registers[Register_B] = 0x00;
    cpu.registers[Register_C] = 0x00;
    TEST_ASSERT_EQUAL_HEX16(0x0000, read_register_pair(cpu, Register_B, Register_C));

    cpu.registers[Register_B] = 0xFF;
    cpu.registers[Register_C] = 0xFF;
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, read_register_pair(cpu, Register_B, Register_C));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_initial_state_matches_dmg_boot_rom_exit);
    RUN_TEST(test_initial_state_clears_interrupt_and_halt_state);
    RUN_TEST(test_initial_state_overwrites_previous_state);
    RUN_TEST(test_initial_flags_are_zero_half_carry_and_carry);
    RUN_TEST(test_read_register_pair_initial_values);
    RUN_TEST(test_read_register_pair_puts_first_register_in_high_byte);
    RUN_TEST(test_read_register_pair_extremes);
    return UNITY_END();
}
