# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Qt6 REQUIRED COMPONENTS Test)

set(CHOBI_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/fixtures")

function(chobi_add_test name)
  cmake_parse_arguments(T "" "" "SOURCES;LIBS;LABELS;WRAPPER" ${ARGN})
  add_executable(${name} ${T_SOURCES})
  target_link_libraries(${name} PRIVATE ${T_LIBS} Qt6::Test)
  target_compile_definitions(${name} PRIVATE CHOBI_FIXTURE_DIR="${CHOBI_FIXTURE_DIR}")
  add_test(NAME ${name} COMMAND ${T_WRAPPER} $<TARGET_FILE:${name}>)
  set_tests_properties(${name} PROPERTIES
    LABELS "${T_LABELS}"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1")  # or Windows CI shows no output
endfunction()

# Unit tests: core logic only (no Qt GUI, no libmpv).
foreach(t awake audio_choice audio_device bijoy chapter episodes language subtitle_choice
          subtitle_finder keymap mini_player now_playing picture_fit play_queue playback_controller
          resume_store screenshot_name shortcuts text time_format track_label version video_choices)
  chobi_add_test(test_${t} SOURCES unit/test_${t}.cpp LIBS chobi_core Qt6::Core LABELS unit)
endforeach()
# It looks through the code for text without a translation.
target_compile_definitions(test_text PRIVATE CHOBI_SOURCE_DIR="${PROJECT_SOURCE_DIR}/src")

# The release scripts, against a stand-in for GitHub.
find_program(CHOBI_GIT git)
find_program(CHOBI_BASH bash)
if(CHOBI_GIT AND CHOBI_BASH AND NOT WIN32)
  foreach(t release setup_release_key)
    add_test(NAME test_${t} COMMAND ${CHOBI_BASH} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_${t}.sh)
    set_tests_properties(test_${t} PROPERTIES LABELS unit)
  endforeach()
endif()

# UI test: real MainWindow, fake engine, offscreen platform.
chobi_add_test(test_main_window SOURCES ui/test_main_window.cpp ui/FakeEngine.h
  LIBS chobi_app LABELS ui)

chobi_add_test(test_queue SOURCES ui/test_queue.cpp ui/FakeEngine.h
  LIBS chobi_app LABELS ui)

chobi_add_test(test_continue_watching SOURCES ui/test_continue_watching.cpp ui/FakeEngine.h
  LIBS chobi_app LABELS ui)

chobi_add_test(test_start_screen SOURCES ui/test_start_screen.cpp ui/FakeEngine.h
  LIBS chobi_app LABELS ui)

if(NOT WIN32)
  chobi_add_test(test_app_entry SOURCES ui/test_app_entry.cpp ui/FakeEngine.h
    LIBS chobi_app LABELS ui)
  target_compile_definitions(test_app_entry PRIVATE
    CHOBI_LINUX_FILES="${PROJECT_SOURCE_DIR}/packaging/linux")
endif()

chobi_add_test(test_seek_slider SOURCES ui/test_seek_slider.cpp LIBS chobi_app LABELS ui)

# Look and layout: theme, bars at every width, menus, settings, blur regions, program icon.
chobi_add_test(test_look SOURCES ui/test_look.cpp ui/FakeEngine.h LIBS chobi_app LABELS ui)
target_compile_definitions(test_look PRIVATE CHOBI_PROGRAM="$<TARGET_FILE:chobi>")
add_dependencies(test_look chobi)
# Next to the program, as when installed: the system's Bangla font has other sizes.
add_custom_command(TARGET test_look POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:test_look>/fonts
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${PROJECT_SOURCE_DIR}/assets/fonts/AnekBangla-SemiBold.ttf $<TARGET_FILE_DIR:test_look>/fonts)
if(WIN32)
  target_link_libraries(test_look PRIVATE shell32 user32)
endif()

chobi_add_test(test_updater SOURCES ui/test_updater.cpp ui/FakeEngine.h
  LIBS chobi_app chobi_monocypher Qt6::Network LABELS ui)

chobi_add_test(test_single_instance SOURCES ui/test_single_instance.cpp
  LIBS chobi_app Qt6::Network LABELS ui)

# Fake desktop services need a session bus of their own; without one the test skips itself.
set(private_bus "")
find_program(CHOBI_DBUS_RUN_SESSION dbus-run-session)
if(CHOBI_DBUS_RUN_SESSION AND NOT WIN32)
  set(private_bus ${CHOBI_DBUS_RUN_SESSION} -- ${CMAKE_COMMAND} -E env CHOBI_PRIVATE_BUS=1)
endif()
chobi_add_test(test_wake_lock SOURCES ui/test_wake_lock.cpp LIBS chobi_app LABELS ui
  WRAPPER ${private_bus})

chobi_add_test(test_media_controls SOURCES ui/test_media_controls.cpp LIBS chobi_app LABELS ui
  WRAPPER ${private_bus})

chobi_add_test(test_media_session SOURCES ui/test_media_session.cpp ui/FakeEngine.h
  ui/FakeMediaControls.h LIBS chobi_app LABELS ui)

# Real libmpv, but no media.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  chobi_add_test(test_pipewire SOURCES integration/test_pipewire.cpp
    LIBS chobi_app Qt6::Network LABELS integration)
endif()

# Integration tests: real libmpv (headless) on generated media.
find_program(CHOBI_BASH bash)
find_program(CHOBI_FFMPEG ffmpeg)
if(CHOBI_BASH AND CHOBI_FFMPEG)
  add_test(NAME generate_fixtures
    COMMAND ${CHOBI_BASH} ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/generate.sh ${CHOBI_FIXTURE_DIR})
  set_tests_properties(generate_fixtures PROPERTIES FIXTURES_SETUP media LABELS integration)

  chobi_add_test(test_mpv_engine SOURCES integration/test_mpv_engine.cpp
    LIBS chobi_app LABELS integration)
  set_tests_properties(test_mpv_engine PROPERTIES FIXTURES_REQUIRED media TIMEOUT 600)

  chobi_add_test(test_next_episode SOURCES integration/test_next_episode.cpp
    LIBS chobi_app LABELS integration)
  set_tests_properties(test_next_episode PROPERTIES FIXTURES_REQUIRED media TIMEOUT 240)
else()
  message(STATUS "bash/ffmpeg not found: integration tests disabled")
endif()
