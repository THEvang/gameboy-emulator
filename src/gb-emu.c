#include <stdio.h>
#include <time.h>

#include "Gameboy/Cartridge.h"
#include "Emulator.h"
#include <SDL2/SDL.h>
#include "Cpu/Interrupts.h"

typedef struct SDL2State {
    SDL_Window* window;
    SDL_Renderer* renderer;
    SDL_Texture* screen;
    // 0 if there is no sound
    SDL_AudioDeviceID audio;
} SDL2State;

#define AUDIO_CHUNK_FRAMES 256
// About 43 ms. Lower values react faster, but the sound can break up.
#define AUDIO_QUEUE_FRAMES 2048
#define AUDIO_FRAME_SIZE (2 * sizeof(int16_t))

int 
sdl2_initialize(SDL2State* s) {

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        printf("SDL ERROR: %s\n", SDL_GetError());
        return 1;
    }

    s->window = SDL_CreateWindow("Gameboy Emulator", 
        SDL_WINDOWPOS_CENTERED, 
        SDL_WINDOWPOS_CENTERED, 
        5*160, 
        5*144, 
        0);
    

    if(!s->window) {
        printf("Failed to create SDL Window: %s\n", SDL_GetError());
        return 1;
    }

    s->renderer = SDL_CreateRenderer(
        s->window,
        -1,
        SDL_RENDERER_ACCELERATED
    );

    if(!s->renderer) {
        printf("SDL ERROR: Unable to create renderer: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetRenderDrawColor(s->renderer, 255, 255, 255, 255);

    SDL_Texture* texture = SDL_CreateTexture(s->renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 160, 144);
    if(!texture) {
        printf("Failed to create SDL Texture: %s\n", SDL_GetError());
    }
    s->screen = texture;
	
    return 0;    
}

// The emulator still runs without sound if this fails
void
sdl2_initialize_audio(SDL2State* s) {

    s->audio = 0;

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        printf("SDL ERROR: Unable to initialize audio: %s\n", SDL_GetError());
        return;
    }

    SDL_AudioSpec spec = {0};
    spec.freq = APU_SAMPLE_RATE;
    spec.format = AUDIO_S16SYS;
    spec.channels = 2;
    spec.samples = 512;

    s->audio = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);
    if (s->audio == 0) {
        printf("SDL ERROR: Unable to open audio device: %s\n", SDL_GetError());
        return;
    }
    SDL_PauseAudioDevice(s->audio, 0);
}

// Moves samples from the APU to SDL. Waits while enough sound is queued,
// which keeps the emulator at the speed of the original Game Boy.
void
sdl2_play_audio(Apu* apu, SDL2State* s) {

    if (apu->sample_frames < AUDIO_CHUNK_FRAMES) {
        return;
    }

    SDL_QueueAudio(s->audio, apu->samples, (Uint32) ((size_t) apu->sample_frames * AUDIO_FRAME_SIZE));
    apu->sample_frames = 0;

    // Give up after a while, in case the device stops playing
    for (int i = 0; i < 100 && SDL_GetQueuedAudioSize(s->audio) > AUDIO_QUEUE_FRAMES * AUDIO_FRAME_SIZE; i++) {
        SDL_Delay(1);
    }
}

void 
sdl2_render(GameBoyState* gameboy, SDL2State* s) {

    SDL_RenderClear(s->renderer);
    SDL_UpdateTexture(s->screen, NULL, (void*) &(gameboy->ppu.screen_buffer[0]), 4 * 160);
    SDL_RenderCopy(s->renderer, s->screen, NULL, NULL);
    SDL_RenderPresent(s->renderer);
}

void gb_key_down(MemoryBankController* mc, Button button) {
    mc->buttons = (uint8_t) (mc->buttons & ~button);
    gb_request_interrupt(mc, Interrupts_Joypad);
}

void gb_key_up(MemoryBankController* mc, Button button) {
    mc->buttons = (uint8_t) (mc->buttons | button);
}

void gb_init_emulator(GameboyRomBuffer* rom, CartridgeHeader* header, GameBoyState* gameboy_state) {

    gameboy_state->memory_bank_controller.rom = rom->data;
    gb_memory_set_initial_state(&gameboy_state->memory_bank_controller, header);
    
    gameboy_state->ppu = (PPU) {{0},  {0xFFFFFFFF, 0xA9A9A9FF, 0x545454FF, 0x000000FF}, 0};

    gameboy_state->timer.prev_delay = false;
    gameboy_state->timer.tima_has_overflowed = false;
    gameboy_state->timer.tima_speed = 1024;
    gameboy_state->memory_bank_controller.div_register = 0xABCC;

    gb_cpu_set_initial_state(&gameboy_state->cpu);
}

int
sdl2_handle_input(Input* i) {

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
        
        case SDL_QUIT:
            i->type = Quit;
            return 1;
        
        case SDL_WINDOWEVENT:
            if(event.window.event == SDL_WINDOWEVENT_CLOSE) {
                i->type = Quit;
                return 1;
            }
            break;
        
        case SDL_KEYDOWN:
            i->type = KeyDown;
            switch(event.key.keysym.sym) {
                case SDLK_z:
                    i->button = Button_A;
                    return 1;
                case SDLK_x:
                    i->button = Button_B;
                    return 1;
                case SDLK_RETURN:
                    i->button = Button_Start;
                    return 1;
                case SDLK_BACKSPACE:
                    i->button = Button_Select;
                    return 1;
                case SDLK_w:
                    i->button = Button_Up;
                    return 1;
                case SDLK_s:
                    i->button = Button_Down;
                    return 1;
                case SDLK_d:
                    i->button = Button_Right;
                    return 1;
                case SDLK_a:
                    i->button = Button_Left;
                    return 1;
                default:
                    break;
            }
        break;

        case SDL_KEYUP:
            i->type = KeyUp;
            switch(event.key.keysym.sym) {
                case SDLK_z:
                    i->button = Button_A;
                    return 1;
                case SDLK_x:
                    i->button = Button_B;
                    return 1;
                case SDLK_RETURN:
                    i->button = Button_Start;
                    return 1;
                case SDLK_BACKSPACE:
                    i->button = Button_Select;
                    return 1;
                case SDLK_w:
                    i->button = Button_Up;
                    return 1;
                case SDLK_s:
                    i->button = Button_Down;
                    return 1;
                case SDLK_d:
                    i->button = Button_Right;
                    return 1;
                case SDLK_a:
                    i->button = Button_Left;
                    return 1;
                default:
                    break;
            }
        break;

        default:
            break;
        }
    }

    return 0;
}

void gb_run_emulator(GameBoyState* gameboy_state, SDL2State* s) {

    clock_t start = clock(); 
    clock_t stop = clock();
    bool was_in_vblank = false;

    while (true) {
      
        gb_run(gameboy_state);

        const bool in_vblank = gameboy_state->memory_bank_controller.memory[0xFF44] > 144;
        bool should_render = false;
        if(s->audio != 0) {
            // Audio sets the speed, so every frame is shown
            sdl2_play_audio(&gameboy_state->memory_bank_controller.apu, s);
            should_render = in_vblank && !was_in_vblank;
        } else {
            double duration =  (double) (stop - start) / CLOCKS_PER_SEC;
            should_render = duration >= 16e-3 && in_vblank;
        }
        was_in_vblank = in_vblank;

        if(should_render) {
            start = clock();

            Input i;
            if(sdl2_handle_input(&i)) {
                switch(i.type) {
                    case Quit:
                        return;
                    case KeyUp:
                        gb_key_up(&gameboy_state->memory_bank_controller, i.button);
                        break;
                    case KeyDown:
                        gb_key_down(&gameboy_state->memory_bank_controller, i.button);
                        break;
                }
            }

            sdl2_render(gameboy_state, s);
        }

        stop = clock();
    }
}

int 
main(int argc, char* argv[]) {

    if (argc != 2) {
    	printf("Usage: gb-emu rom\n");
        return EXIT_FAILURE;
    }

    char* rom_path = argv[1];

    GameboyRomBuffer rom;
    if(gb_load_rom(&rom, rom_path) < 0) {
        printf("ERROR\tFailed loading rom\t%s\n", rom_path);
        return EXIT_FAILURE;
    }

    SDL2State s;
    sdl2_initialize(&s);
    sdl2_initialize_audio(&s);

    CartridgeHeader header;
    gb_parse_header(&rom, &header);

    GameBoyState gameboy_state;
    gb_init_emulator(&rom, &header, &gameboy_state);
    gb_run_emulator(&gameboy_state, &s);

    
    if(s.audio != 0) {
        SDL_CloseAudioDevice(s.audio);
    }
    SDL_DestroyRenderer(s.renderer);
    SDL_DestroyTexture(s.screen);
    SDL_DestroyWindow(s.window);

    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    
    return EXIT_SUCCESS;
}
