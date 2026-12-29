add_executable(blargg-runner blargg-runner.c)
target_include_directories(blargg-runner PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(blargg-runner PRIVATE project_warnings gb-core)

set(BLARGG_ROM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/gb-test-roms)
file(GLOB_RECURSE BLARGG_ROMS CONFIGURE_DEPENDS ${BLARGG_ROM_DIR}/*.gb)

if(NOT BLARGG_ROMS)
    message(WARNING "Blargg test ROMs not found, so no tests were added. "
        "Run 'git submodule update --init' and configure again.")
endif()

foreach(rom IN LISTS BLARGG_ROMS)
    file(RELATIVE_PATH name ${BLARGG_ROM_DIR} ${rom})
    string(REGEX REPLACE "\\.gb$" "" name ${name})
    # The first path component (e.g. cpu_instrs) is the label, for use with ctest -L
    string(REGEX REPLACE "/.*" "" group ${name})
    # Some file names contain spaces, commas and parentheses
    string(REGEX REPLACE "[^A-Za-z0-9_/-]+" "_" name ${name})

    add_test(NAME blargg/${name} COMMAND blargg-runner ${rom})
    set_tests_properties(blargg/${name} PROPERTIES LABELS ${group} TIMEOUT 300)
endforeach()

add_subdirectory(unit)
