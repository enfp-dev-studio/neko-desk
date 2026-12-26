# One program file with everything inside.
#   cmake -S win -B build/win && cmake --build build/win --config Release
cmake_minimum_required(VERSION 3.20)
project(NekoDesk VERSION 1.0.0 LANGUAGES CXX RC)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>") # nothing to install first
cmake_path(GET CMAKE_CURRENT_SOURCE_DIR PARENT_PATH ROOT)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(MOTION "${CMAKE_CURRENT_BINARY_DIR}/motion_data.h")
add_custom_command(OUTPUT "${MOTION}" DEPENDS "${ROOT}/assets/motion.json" "${ROOT}/tools/gen_motion.py"
    COMMAND Python3::Interpreter "${ROOT}/tools/gen_motion.py" "${ROOT}/assets/motion.json" "${MOTION}")

# Every picture and sound becomes a resource: sounds/purr.wav is SOUNDS_PURR_WAV.
file(GLOB_RECURSE FILES CONFIGURE_DEPENDS RELATIVE "${ROOT}/assets" "${ROOT}/assets/*.png" "${ROOT}/assets/*.wav")
foreach(FILE IN LISTS FILES)
    string(TOUPPER "${FILE}" NAME)
    string(REGEX REPLACE "[^A-Z0-9]" "_" NAME "${NAME}")
    string(APPEND ASSETS "${NAME} RCDATA \"${ROOT}/assets/${FILE}\"\n")
endforeach()
string(REPLACE "." "," VERSION_COMMAS "${PROJECT_VERSION}")
configure_file(app.rc.in app.rc @ONLY)

set(SOURCES main.cpp Cats.cpp Letters.cpp Panels.cpp Password.cpp Pictures.cpp Settings.cpp Sounds.cpp
    ../core/neko.cpp ../core/keys.cpp ../core/neko_text.cpp "${MOTION}" "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
add_executable(NekoDesk WIN32 ${SOURCES})
set_target_properties(NekoDesk PROPERTIES OUTPUT_NAME "Neko Desk")
# Checks, not part of the app.
add_executable(letters EXCLUDE_FROM_ALL ../tests/win/letters.cpp Letters.cpp)
add_executable(frames EXCLUDE_FROM_ALL ../tests/win/frames.cpp ${SOURCES})
add_executable(watch EXCLUDE_FROM_ALL ../tests/win/watch.cpp)
target_link_libraries(watch PRIVATE d3d11 dxgi winmm)
file(READ Cats.cpp CATS)
string(REPLACE "if (!hidden) show(nk_answer(" "if (!hidden) DwmFlush(), lastBeat = seconds(), show(nk_answer(" LATE "${CATS}") # the app, but every answer a frame late: the checks have to notice
if(LATE STREQUAL CATS)
    message(FATAL_ERROR "Cats.cpp answers a key in another way now: make it late here again")
endif()
file(CONFIGURE OUTPUT late/Cats.cpp CONTENT "${LATE}" @ONLY)
list(TRANSFORM SOURCES REPLACE "^Cats.cpp$" "${CMAKE_CURRENT_BINARY_DIR}/late/Cats.cpp" OUTPUT_VARIABLE LATE_SOURCES)
add_executable(late WIN32 EXCLUDE_FROM_ALL ${LATE_SOURCES})
target_include_directories(late PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
add_executable(plain WIN32 EXCLUDE_FROM_ALL ../tests/win/plain.cpp)
add_executable(rules EXCLUDE_FROM_ALL ../tests/core_test.cpp ../core/neko.cpp ../core/keys.cpp ../core/neko_text.cpp "${MOTION}")
foreach(PROGRAM NekoDesk late letters frames watch plain rules)
    target_include_directories(${PROGRAM} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(${PROGRAM} PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00 NK_VERSION=L"${PROJECT_VERSION}")
    target_link_libraries(${PROGRAM} PRIVATE d2d1 dwrite dwmapi shcore windowscodecs xaudio2 uiautomationcore ole32 oleaut32 shell32 imm32 user32 gdi32 advapi32)
    if(MSVC)
        target_compile_options(${PROGRAM} PRIVATE /W4 /utf-8 /permissive- /MP)
        target_link_options(${PROGRAM} PRIVATE /MANIFEST:NO) # ours is among the resources
    endif()
endforeach()
