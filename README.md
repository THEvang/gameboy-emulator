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

### Unit tests

Unit tests use [Unity](https://github.com/ThrowTheSwitch/Unity), which CMake downloads when you configure. They live in `tests/unit` and don't need the ROM submodule. CI runs them on every push and pull request.

```
ctest --preset gcc-release -L unit
```

To add a test file, create `tests/unit/test_<name>.c` with a `main` that calls `RUN_TEST` for each test, then add `add_unit_test(test_<name>)` to `tests/unit/CMakeLists.txt`.
