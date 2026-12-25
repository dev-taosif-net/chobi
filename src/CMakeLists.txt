# SPDX-License-Identifier: GPL-3.0-or-later

# Toolkit-free logic: no Qt, no libmpv. Unit-tested on its own.
add_library(chobi_core STATIC
  core/Awake.cpp
  core/Episodes.cpp
  core/KeyMap.cpp
  core/Version.cpp
  core/AudioChoice.cpp
  core/Language.cpp
  core/MediaFormats.cpp
  core/MiniPlayer.cpp
  core/PictureFit.cpp
  core/PlaybackController.cpp
  core/ResumeStore.cpp
  core/ScreenshotName.cpp
  core/SubtitleFinder.cpp
  core/TimeFormat.cpp
  core/TrackLabel.cpp
)
target_include_directories(chobi_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(chobi_core PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Engine (libmpv) and Qt Widgets UI.
add_library(chobi_app STATIC
  engine/PlayerEngine.h
  engine/GlassBlur.cpp
  engine/MpvEngine.cpp
  engine/MpvVideoWidget.cpp
  app/Background.cpp
  app/Bench.cpp
  app/ControlsBar.cpp
  app/FullscreenTransition.cpp
  app/GlassMenu.cpp
  app/GlassPanel.cpp
  app/Icons.cpp
  app/MainWindow.cpp
  app/MediaPath.cpp
  app/MediaProbe.cpp
  app/NextEpisodeBar.cpp
  app/PlaybackAwake.cpp
  app/ResumeService.cpp
  app/Screenshots.cpp
  app/SeekHint.cpp
  app/SeekSlider.cpp
  app/Settings.cpp
  app/SettingsDialog.cpp
  app/SingleInstance.cpp
  app/StageView.cpp
  app/StayOnTop.cpp
  app/Style.cpp
  app/Theme.cpp
  app/TitleBar.cpp
  app/UpdateBar.cpp
  app/UpdateManifest.cpp
  app/Updater.cpp
)
target_link_libraries(chobi_app PUBLIC
  chobi_core Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets Qt6::Network Libmpv::Libmpv
  PRIVATE chobi_monocypher)
target_compile_definitions(chobi_app PUBLIC CHOBI_VERSION="${PROJECT_VERSION}"
  PRIVATE CHOBI_UPDATE_PUBLIC_KEY="${CHOBI_UPDATE_PUBLIC_KEY}")
# Keeping the screen on during playback.
if(WIN32)
  target_sources(chobi_app PRIVATE app/WakeLockWindows.cpp app/WarmUpWindows.cpp)
else()
  target_sources(chobi_app PRIVATE app/WakeLockLinux.cpp app/WarmUpLinux.cpp)
  target_link_libraries(chobi_app PUBLIC Qt6::DBus)
endif()
if(NOT CHOBI_ENABLE_UPDATER)
  target_compile_definitions(chobi_app PRIVATE CHOBI_DISABLE_UPDATER)
endif()

# The interface font, inside the program so it looks the same everywhere.
qt_add_resources(chobi_app chobi_fonts PREFIX /fonts BASE ${PROJECT_SOURCE_DIR}/assets/fonts FILES
  ${PROJECT_SOURCE_DIR}/assets/fonts/Geist-Regular.ttf
  ${PROJECT_SOURCE_DIR}/assets/fonts/Geist-Medium.ttf
  ${PROJECT_SOURCE_DIR}/assets/fonts/Geist-SemiBold.ttf
)
if(WIN32)
  target_link_libraries(chobi_app PRIVATE dwmapi gdi32 ole32)  # dark title bar, fullscreen, audio
endif()

qt_add_executable(chobi WIN32 main.cpp)
target_link_libraries(chobi PRIVATE chobi_app)
if(WIN32)
  # Icon and version details of chobi.exe: Explorer, taskbar, shortcuts and file types show them.
  enable_language(RC)
  configure_file(${PROJECT_SOURCE_DIR}/packaging/windows/chobi.rc.in chobi.rc @ONLY)
  target_sources(chobi PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/chobi.rc)
endif()

include(GNUInstallDirs)
install(TARGETS chobi RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
