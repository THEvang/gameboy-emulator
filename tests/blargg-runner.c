// Runs a blargg test ROM without a window, prints its text output and
// exits with 0 if the ROM reports that it passed, 1 otherwise.
//
// The ROMs report their result in one of two ways:
//  - The older ones (cpu_instrs, instr_timing, mem_timing) send their text over
//    the serial port: the character is put in SB, then 0x81 is written to SC.
//  - The newer ones only use cartridge RAM: a status byte at 0xA000 (0x80 while
//    running, then 0 for pass), the signature DE B0 61, then the text at 0xA004.

#include "Gameboy/Cartridge.h"
#include "Gameboy/Gameboy.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SERIAL_DATA 0xFF01
#define SERIAL_CONTROL 0xFF02
#define SERIAL_START_TRANSFER 0x81

#define RAM_STATUS 0
#define RAM_SIGNATURE 1
#define RAM_TEXT 4
#define RAM_TEXT_MAX 0x1FFC
#define STATUS_RUNNING 0x80

// The slowest passing ROM, cpu_instrs, needs about 25 million steps.
#define MAX_STEPS 60000000L
// Lets the ROM print the rest of the line after "Failed", e.g. an error code.
#define STEPS_AFTER_SERIAL_RESULT 400000L

typedef enum Result {
    Result_None,
    Result_Passed,
    Result_Failed
} Result;

typedef struct TestRun {
    GameBoyState gb;
    char serial_text[8192];
    size_t serial_length;
    // Set once the ROM has reported through cartridge RAM that it is running.
    bool ram_test_started;
} TestRun;

// Same start state as gb_init_emulator in gb-emu.c, which can't be used without SDL.
static void initialize(GameBoyState* gb, GameboyRomBuffer* rom) {

    CartridgeHeader header;
    gb_parse_header(rom, &header);

    gb->memory_bank_controller.rom = rom->data;
    gb_memory_set_initial_state(&gb->memory_bank_controller, &header);
    gb->timer.tima_speed = 1024;
    gb->memory_bank_controller.div_register = 0xABCC;
    gb_cpu_set_initial_state(&gb->cpu);
}

// The emulator has no serial port, so take the character and end the transfer here.
static Result poll_serial(TestRun* run) {

    uint8_t* memory = run->gb.memory_bank_controller.memory;
    if (memory[SERIAL_CONTROL] != SERIAL_START_TRANSFER) {
        return Result_None;
    }
    memory[SERIAL_CONTROL] = 0;

    if (run->serial_length < sizeof(run->serial_text) - 1) {
        run->serial_text[run->serial_length++] = (char) memory[SERIAL_DATA];
    }

    if (strstr(run->serial_text, "Failed")) {
        return Result_Failed;
    }
    return strstr(run->serial_text, "Passed") ? Result_Passed : Result_None;
}

static bool has_ram_signature(const TestRun* run) {

    const uint8_t signature[] = {0xDE, 0xB0, 0x61};
    return memcmp(&run->gb.memory_bank_controller.ram[RAM_SIGNATURE], signature, sizeof(signature)) == 0;
}

static Result poll_ram(TestRun* run) {

    const uint8_t status = run->gb.memory_bank_controller.ram[RAM_STATUS];
    if (!has_ram_signature(run)) {
        return Result_None;
    }
    if (status == STATUS_RUNNING) {
        run->ram_test_started = true;
        return Result_None;
    }
    // The signature is written before the status, so the status is only a
    // result once the ROM has been seen running.
    if (!run->ram_test_started) {
        return Result_None;
    }
    return status == 0 ? Result_Passed : Result_Failed;
}

int main(int argc, char* argv[]) {

    if (argc != 2) {
        fprintf(stderr, "Usage: blargg-runner rom\n");
        return EXIT_FAILURE;
    }

    GameboyRomBuffer rom;
    if (gb_load_rom(&rom, argv[1]) < 0) {
        fprintf(stderr, "Failed loading rom %s\n", argv[1]);
        return EXIT_FAILURE;
    }

    TestRun run = {0};
    initialize(&run.gb, &rom);

    Result result = Result_None;
    long last_step = MAX_STEPS;

    for (long step = 0; step < last_step; step++) {
        gb_run(&run.gb);

        const Result serial_result = poll_serial(&run);
        if (serial_result != Result_None) {
            if (result == Result_None) {
                last_step = step + STEPS_AFTER_SERIAL_RESULT;
            }
            result = serial_result;
        }

        if (result == Result_None) {
            result = poll_ram(&run);
            if (result != Result_None) {
                break;
            }
        }
    }

    if (has_ram_signature(&run)) {
        printf("%.*s\n", RAM_TEXT_MAX, (const char*) &run.gb.memory_bank_controller.ram[RAM_TEXT]);
    } else {
        printf("%s\n", run.serial_text);
    }

    if (result == Result_None) {
        printf("Timed out: no result after %ld steps\n", MAX_STEPS);
    }

    free(rom.data);
    return result == Result_Passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
