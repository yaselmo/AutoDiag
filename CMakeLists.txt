cmake_minimum_required(VERSION 3.16)
project(AutoDiag VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(autodiag_core
    src/elm327.cpp
    src/obd.cpp
    src/dtc.cpp
    src/intelligence.cpp
    src/output.cpp
)
target_include_directories(autodiag_core PUBLIC include)
target_compile_options(autodiag_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(autodiag main.cpp)
target_link_libraries(autodiag PRIVATE autodiag_core)
target_compile_options(autodiag PRIVATE -Wall -Wextra -Wpedantic)
install(TARGETS autodiag RUNTIME DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
    add_executable(autodiag_unit tests/unit.cpp)
    target_link_libraries(autodiag_unit PRIVATE autodiag_core)
    add_test(NAME unit COMMAND autodiag_unit)

    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME serial_integration
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration.py"
                "$<TARGET_FILE:autodiag>")
    set_tests_properties(serial_integration PROPERTIES TIMEOUT 30)

    set(AUTODIAG_ELM_EMULATOR_PYTHON "" CACHE FILEPATH
        "Python interpreter with ELM327-emulator installed for the optional smoke test")
    if(AUTODIAG_ELM_EMULATOR_PYTHON)
        add_test(NAME elm327_emulator
            COMMAND "${AUTODIAG_ELM_EMULATOR_PYTHON}" -B
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/elm_emulator.py" "$<TARGET_FILE:autodiag>")
        set_tests_properties(elm327_emulator PROPERTIES TIMEOUT 90)
    endif()
endif()
