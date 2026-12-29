include(FetchContent)

# Unity (ThrowTheSwitch) unit test framework, pinned to v2.7.0
FetchContent_Declare(unity
    GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
    GIT_TAG        b6763fbd9cedfacaa89e2ad9fd00d615a234e355 # v2.7.0
    GIT_SHALLOW    FALSE
)
FetchContent_MakeAvailable(unity)

# Adds a unit test executable built from <name>.c and registers it with CTest.
# Every unit test gets the "unit" label, so `ctest -L unit` runs just these.
function(add_unit_test name)
    add_executable(${name} ${name}.c)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(${name} PRIVATE project_warnings gb-core unity::framework)
    add_test(NAME unit/${name} COMMAND ${name})
    set_tests_properties(unit/${name} PROPERTIES LABELS unit TIMEOUT 30)
endfunction()

add_unit_test(test_cpu_registers)
add_unit_test(test_cpu_flags)
add_unit_test(test_apu)
add_unit_test(test_cpu_timing)
