#include "unity.h"

#include "Cpu/Cpu.h"
#include "Cpu/Interpreter.h"
#include "Memory/Memory_Controller.h"

#include <stdio.h>
#include <string.h>

// Machine cycles per instruction, from blargg's instr_timing test ROM
// (tests/gb-test-roms/instr_timing/source/instr_timing.s). 0 marks the
// instructions the ROM doesn't time: STOP, HALT, the CB prefix and the illegal opcodes.
static const int op_times[256] = {
    1,3,2,2,1,1,2,1,5,2,2,2,1,1,2,1,
    0,3,2,2,1,1,2,1,3,2,2,2,1,1,2,1,
    2,3,2,2,1,1,2,1,2,2,2,2,1,1,2,1,
    2,3,2,2,3,3,3,1,2,2,2,2,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    2,2,2,2,2,2,0,2,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    2,3,3,4,3,4,2,4,2,4,3,0,3,6,2,4,
    2,3,3,0,3,4,2,4,2,4,3,0,3,0,2,4,
    3,3,2,0,0,4,2,4,4,1,4,0,0,0,2,4,
    3,3,2,1,0,4,2,4,3,2,4,1,0,0,2,4,
};

// Same as op_times, but for conditional jumps, calls and returns that are taken.
static const int op_times_taken[256] = {
    1,3,2,2,1,1,2,1,5,2,2,2,1,1,2,1,
    0,3,2,2,1,1,2,1,3,2,2,2,1,1,2,1,
    3,3,2,2,1,1,2,1,3,2,2,2,1,1,2,1,
    3,3,2,2,3,3,3,1,3,2,2,2,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    2,2,2,2,2,2,0,2,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,2,1,
    5,3,4,4,6,4,2,4,5,4,4,0,6,6,2,4,
    5,3,4,0,6,4,2,4,5,4,4,0,6,0,2,4,
    3,3,2,0,0,4,2,4,4,1,4,0,0,0,2,4,
    3,3,2,1,0,4,2,4,3,2,4,1,0,0,2,4,
};

// Including the CB prefix.
static const int cb_op_times[256] = {
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
    2,2,2,2,2,2,3,2,2,2,2,2,2,2,3,2,
    2,2,2,2,2,2,3,2,2,2,2,2,2,2,3,2,
    2,2,2,2,2,2,3,2,2,2,2,2,2,2,3,2,
    2,2,2,2,2,2,3,2,2,2,2,2,2,2,3,2,
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
    2,2,2,2,2,2,4,2,2,2,2,2,2,2,4,2,
};

#define CODE_ADDRESS 0xC000
#define HL_ADDRESS 0xC100
#define STACK_ADDRESS 0xDFF0
#define FLAGS_ALL 0xF0

// Mismatches are collected so a failure lists every wrong opcode at once.
typedef struct Mismatches {
    char text[4096];
    size_t length;
    int count;
} Mismatches;

// A cartridge without a memory bank controller and an empty ROM; the code runs from work RAM.
typedef struct Machine {
    MemoryBankController mc;
    uint8_t rom[0x8000];
} Machine;

void setUp(void) {}
void tearDown(void) {}

static void init_machine(Machine* machine) {

    memset(machine, 0, sizeof(*machine));

    CartridgeHeader header = {0};
    header.type = MB_ROM_ONLY;
    header.rom_banks = 2;
    machine->mc.rom = machine->rom;
    gb_memory_set_initial_state(&machine->mc, &header);
}

// Runs one instruction from work RAM, with every operand byte 0, and returns its machine cycles.
static int machine_cycles(Machine* machine, const uint8_t* code, size_t code_length, uint8_t flags) {

    MemoryBankController* mc = &machine->mc;
    memset(&mc->memory[CODE_ADDRESS], 0, 4);
    memcpy(&mc->memory[CODE_ADDRESS], code, code_length);

    Cpu cpu = {0};
    gb_cpu_set_initial_state(&cpu);
    cpu.program_counter = CODE_ADDRESS;
    cpu.stack_ptr = STACK_ADDRESS;
    cpu.registers[Register_H] = (uint8_t) (HL_ADDRESS >> 8);
    cpu.registers[Register_L] = (uint8_t) (HL_ADDRESS & 0xFF);
    cpu.registers[Register_F] = flags;

    return gb_execute((Opcode) code[0], &cpu, mc) / 4;
}

// Bits 3 and 4 of a conditional opcode select NZ, Z, NC or C.
static bool is_condition_taken(uint8_t opcode, uint8_t flags) {
    const bool flag_set = (flags & FLAGS_ALL) != 0;
    const bool needs_flag_set = (opcode >> 3) & 1;
    return flag_set == needs_flag_set;
}

// Same format as the ROM's output: opcode:measured-correct, in machine cycles.
static bool check(Mismatches* mismatches, const char* prefix, uint8_t opcode, int measured, int expected) {

    if (measured == expected) {
        return true;
    }
    mismatches->count++;
    if (mismatches->length < sizeof(mismatches->text) - 32) {
        mismatches->length += (size_t) snprintf(&mismatches->text[mismatches->length],
            sizeof(mismatches->text) - mismatches->length,
            " %s%02X:%d-%d", prefix, opcode, measured, expected);
    }
    return false;
}

static void test_instructions_take_documented_cycles(void) {

    Machine machine;
    init_machine(&machine);
    Mismatches mismatches = {0};
    const uint8_t flag_values[] = {0, FLAGS_ALL};

    for (int i = 0; i < 256; i++) {
        const uint8_t opcode = (uint8_t) i;
        if (op_times[opcode] == 0) {
            continue;
        }

        for (size_t f = 0; f < sizeof(flag_values); f++) {
            const uint8_t flags = flag_values[f];
            const int expected = is_condition_taken(opcode, flags) ? op_times_taken[opcode] : op_times[opcode];
            if (!check(&mismatches, "", opcode, machine_cycles(&machine, &opcode, 1, flags), expected)) {
                break;
            }
        }
    }

    if (mismatches.count > 0) {
        TEST_FAIL_MESSAGE(mismatches.text);
    }
}

static void test_cb_instructions_take_documented_cycles(void) {

    Machine machine;
    init_machine(&machine);
    Mismatches mismatches = {0};

    for (int i = 0; i < 256; i++) {
        const uint8_t code[] = {0xCB, (uint8_t) i};
        check(&mismatches, "CB ", code[1], machine_cycles(&machine, code, sizeof(code), 0), cb_op_times[i]);
    }

    if (mismatches.count > 0) {
        TEST_FAIL_MESSAGE(mismatches.text);
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_instructions_take_documented_cycles);
    RUN_TEST(test_cb_instructions_take_documented_cycles);
    return UNITY_END();
}
