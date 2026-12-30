# SPDX-License-Identifier: GPL-3.0-or-later

# Toolkit-free logic: no Qt, no libmpv. Unit-tested on its own.
add_library(chobi_core STATIC
  core/AudioDevice.cpp
  core/Awake.cpp
  core/Bijoy.cpp
  core/Chapter.cpp
  core/Episodes.cpp
  core/KeyMap.cpp
  core/Version.cpp
  core/VideoChoices.cpp
  core/AudioChoice.cpp
  core/Language.cpp
  core/MediaFormats.cpp
  core/MiniPlayer.cpp
  core/NowPlaying.cpp
  core/PictureFit.cpp
  core/PlayQueue.cpp
  core/PlaybackController.cpp
  core/PlaybackSpeed.cpp
  core/ResumeStore.cpp
  core/ScreenshotName.cpp
  core/Shortcuts.cpp
  core/SubtitleChoice.cpp
  core/SubtitleFinder.cpp
  core/Text.cpp
  core/TextBangla.cpp
  core/TimeFormat.cpp
  core/TrackLabel.cpp
)
target_include_directories(chobi_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(chobi_core PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# Engine (libmpv) and Qt Widgets UI.
add_library(chobi_app STATIC
  engine/PlayerEngine.h
  engine/ClipWriter.cpp
  engine/GlassBlur.cpp
  engine/MpvEngine.cpp
  engine/MpvVideoWidget.cpp
  engine/PipeWire.cpp
  engine/Thumbnailer.cpp
  app/AppEntry.cpp
  app/Background.cpp
  app/Bench.cpp
  app/BijoySubtitles.cpp
  app/ContinueList.cpp
  app/ControlsBar.cpp
  app/FullscreenTransition.cpp
  app/GlassDialog.cpp
  app/GlassMenu.cpp
  app/GlassPanel.cpp
  app/Icons.cpp
  app/MainWindow.cpp
  app/MediaPath.cpp
  app/MediaControls.h
  app/MediaProbe.cpp
  app/MediaSession.cpp
  app/NextEpisodeBar.cpp
  app/PlaybackAwake.cpp
  app/QueueDialog.cpp
  app/ResumeService.cpp
  app/Screenshots.cpp
  app/SeekHint.cpp
  app/SeekSlider.cpp
  app/Settings.cpp
  app/SettingsDialog.cpp
  app/ShortcutsDialog.cpp
  app/SingleInstance.cpp
  app/StageView.cpp
  app/StartScreen.cpp
  app/StayOnTop.cpp
  app/Style.cpp
  app/Theme.cpp
  app/TitleBar.cpp
  app/UiText.cpp
  app/UnfinishedVideos.cpp
  app/UpdateBar.cpp
  app/UpdateManifest.cpp
  app/Updater.cpp
)
target_link_libraries(chobi_app PUBLIC
  chobi_core Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets Qt6::Network Libmpv::Libmpv
  PRIVATE chobi_monocypher)
target_compile_definitions(chobi_app PUBLIC CHOBI_VERSION="${PROJECT_VERSION}"
  PRIVATE CHOBI_UPDATE_PUBLIC_KEY="${CHOBI_UPDATE_PUBLIC_KEY}")
# Keeping the screen on during playback, and media keys.
if(WIN32)
  target_sources(chobi_app PRIVATE app/MediaControlsWindows.cpp app/SystemMediaWindows.cpp
    app/MenuDismissalOther.cpp
    app/WakeLockWindows.cpp app/WarmUpWindows.cpp)
else()
  target_sources(chobi_app PRIVATE app/MediaControlsLinux.cpp app/MenuDismissalLinux.cpp
    app/TitleBarColorLinux.cpp app/WakeLockLinux.cpp
    app/WarmUpLinux.cpp)
  # The desktop is told the same file types here as in the menu entry.
  set(desktop_file ${PROJECT_SOURCE_DIR}/packaging/linux/io.github.dev_taosif_net.Chobi.desktop)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${desktop_file})
  file(STRINGS ${desktop_file} mime_types REGEX "^MimeType=")
  string(REGEX REPLACE "^MimeType=" "" mime_types "${mime_types}")
  string(REGEX REPLACE "\\\\?;" " " mime_types "${mime_types}")  # file(STRINGS) escapes them
  set_source_files_properties(app/MediaControlsLinux.cpp PROPERTIES
    COMPILE_DEFINITIONS "CHOBI_MIME_TYPES=\"${mime_types}\"")
  target_link_libraries(chobi_app PUBLIC Qt6::DBus PRIVATE PkgConfig::WaylandClient)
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
