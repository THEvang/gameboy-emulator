# gameboy-emulator
A Gameboy emulator written in C.

[![CMake on multiple platforms](https://github.com/THEvang/gameboy-emulator/actions/workflows/cmake-multi-platform.yml/badge.svg)](https://github.com/THEvang/gameboy-emulator/actions/workflows/cmake-multi-platform.yml)

## Building

The emulator depends on SDL2.

`mkdir build && cmake -B build .`
`cd build && make -j7`

## Testing

The tests run [blargg's test ROMs](https://github.com/retrio/gb-test-roms) without opening a window, and read each result from the serial port or cartridge RAM.

```
git submodule update --init
cmake --preset gcc-release
cmake --build --preset gcc-release
ctest --preset gcc-release -j4
```

Add `-L cpu_instrs` to run one group of ROMs, or `-V` to also see the output of ROMs that pass. Many ROMs currently fail because the emulator doesn't support what they test yet.
