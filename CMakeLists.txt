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
    src/monitor.cpp
    src/output.cpp
)
find_package(Threads REQUIRED)
target_link_libraries(autodiag_core PUBLIC Threads::Threads)
target_include_directories(autodiag_core PUBLIC include)
target_compile_options(autodiag_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(autodiag main.cpp)
target_link_libraries(autodiag PRIVATE autodiag_core)
target_compile_options(autodiag PRIVATE -Wall -Wextra -Wpedantic)
option(AUTODIAG_BUILD_TUI "Enable the FTXUI --live dashboard" OFF)
option(AUTODIAG_FETCH_FTXUI "Fetch pinned FTXUI if it is not installed" OFF)
if(AUTODIAG_BUILD_TUI)
    find_package(ftxui 6 CONFIG QUIET)
    if(NOT ftxui_FOUND)
        if(NOT AUTODIAG_FETCH_FTXUI)
            message(FATAL_ERROR "FTXUI 6 is required for AUTODIAG_BUILD_TUI. Install it or enable AUTODIAG_FETCH_FTXUI.")
        endif()
        include(FetchContent)
        FetchContent_Declare(ftxui GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI.git
            GIT_TAG v6.1.9 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(ftxui)
    endif()
    target_sources(autodiag PRIVATE ui/terminal.cpp)
    target_compile_definitions(autodiag PRIVATE AUTODIAG_FTXUI)
    target_link_libraries(autodiag PRIVATE ftxui::component ftxui::dom ftxui::screen)
endif()

install(TARGETS autodiag RUNTIME DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
    add_executable(autodiag_unit tests/unit.cpp)
    target_link_libraries(autodiag_unit PRIVATE autodiag_core)
    add_test(NAME unit COMMAND autodiag_unit)

    add_executable(autodiag_monitor_test tests/monitor.cpp)
    target_link_libraries(autodiag_monitor_test PRIVATE autodiag_core)
    add_test(NAME monitor_demo COMMAND autodiag_monitor_test)
    set_tests_properties(monitor_demo PROPERTIES TIMEOUT 10)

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
        if(AUTODIAG_BUILD_TUI)
            add_test(NAME tui_elm327_emulator COMMAND "${AUTODIAG_ELM_EMULATOR_PYTHON}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/tui_emulator.py" "$<TARGET_FILE:autodiag>")
            set_tests_properties(tui_elm327_emulator PROPERTIES TIMEOUT 70)
        endif()
    endif()
endif()

option(AUTODIAG_BUILD_GUI "Build the Qt 6 desktop application" OFF)
if(AUTODIAG_BUILD_GUI)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Gui Qml Quick QuickControls2 SerialPort)
    qt_add_executable(autodiag-gui ui/desktop.cpp ui/desktop.hpp)
    set_target_properties(autodiag-gui PROPERTIES AUTOMOC ON)
    qt_add_resources(autodiag-gui desktop_qml PREFIX "/" FILES ui/Main.qml ui/design/qmldir ui/design/Theme.qml ui/design/Icon.qml
        ui/design/Action.qml ui/design/Field.qml ui/design/Select.qml ui/design/Stepper.qml
        ui/design/Toggle.qml ui/design/Panel.qml ui/design/Badge.qml ui/design/Gauge.qml ui/design/Trend.qml)
    target_link_libraries(autodiag-gui PRIVATE autodiag_core Qt6::Gui Qt6::Qml Qt6::Quick
        Qt6::QuickControls2 Qt6::SerialPort)
    target_compile_options(autodiag-gui PRIVATE -Wall -Wextra -Wpedantic)
    install(TARGETS autodiag-gui RUNTIME DESTINATION bin)
    if(BUILD_TESTING)
        add_test(NAME gui_demo COMMAND autodiag-gui --demo --self-test)
        set_tests_properties(gui_demo PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
            FAIL_REGULAR_EXPRESSION "qrc:/ui/Main.qml:[0-9]+:" TIMEOUT 20)
        if(AUTODIAG_ELM_EMULATOR_PYTHON)
            add_test(NAME gui_elm327_emulator COMMAND "${AUTODIAG_ELM_EMULATOR_PYTHON}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/gui_emulator.py" "$<TARGET_FILE:autodiag-gui>")
            set_tests_properties(gui_elm327_emulator PROPERTIES
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" TIMEOUT 45)
        endif()
    endif()
endif()
