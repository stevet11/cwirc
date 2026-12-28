# CWirc (c) Steve Thielemann KX4XD - 2026. GNU GPL : see COPYING
# CWirc - HexChat morse code plugin
#
# Windows (Visual Studio 2022 Build Tools, from a "x64 Native Tools" prompt) :
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build build
#   cmake --install build --prefix dist      (or see README.windows)
#
# Linux : the Makefile is the usual way, but this works too (needs GTK 3 and
# ALSA development packages).

cmake_minimum_required(VERSION 3.16...3.31)
project(cwirc VERSION 2.2.2 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(GEN ${CMAKE_CURRENT_BINARY_DIR}/gen)
set(FRONTEND cwirc_frontend)

if(WIN32)
  # These two aren't used on Windows : the plugin finds the frontend next to
  # itself and the frontend finds its extensions next to itself
  set(FRONTEND_PATH "${FRONTEND}.exe")
  set(EXTENSIONS_DIR "extensions")
else()
  include(GNUInstallDirs)
  set(PLUGIN_INSTALL_DIRECTORY "$ENV{HOME}/.config/hexchat/addons"
      CACHE PATH "Where HexChat loads plugins from")
  set(FRONTEND_PATH "${CMAKE_INSTALL_FULL_BINDIR}/${FRONTEND}")
  set(EXTENSIONS_DIR "${CMAKE_INSTALL_FULL_LIBDIR}/cwirc/extensions")
endif()

# ---- Generated headers
set(VERSION ${PROJECT_VERSION})
configure_file(${SRC}/common.h.in ${GEN}/common.h @ONLY)

add_executable(mksndinclude ${SRC}/mksndinclude.c)
target_include_directories(mksndinclude PRIVATE ${SRC})
foreach(snd sounder_down sounder_up)
  add_custom_command(
    OUTPUT ${GEN}/${snd}.h
    COMMAND mksndinclude ${snd} ${SRC}/res/${snd}.wav ${GEN}/${snd}.h
    DEPENDS mksndinclude ${SRC}/res/${snd}.wav
    VERBATIM)
endforeach()
add_custom_target(sounds DEPENDS ${GEN}/sounder_down.h ${GEN}/sounder_up.h)

# ---- Common settings
add_library(cwirc_options INTERFACE)
target_include_directories(cwirc_options INTERFACE
    ${GEN} ${SRC} ${CMAKE_CURRENT_SOURCE_DIR}/hexchat)
if(MSVC)
  target_compile_definitions(cwirc_options INTERFACE
      WIN32 _WIN32_WINNT=0x0A00 WINVER=0x0A00 UNICODE _UNICODE
      _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS _USE_MATH_DEFINES)
  # The 2003 code converts between int/double/size_t freely : don't drown
  # real warnings in those
  target_compile_options(cwirc_options INTERFACE /W3 /utf-8 /wd4244 /wd4267
      /wd4146)
  # One self-contained DLL/EXE each : no Visual C++ runtime to install
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
elseif(WIN32)
  target_compile_definitions(cwirc_options INTERFACE
      _WIN32_WINNT=0x0A00 WINVER=0x0A00 _USE_MATH_DEFINES)
else()
  target_compile_definitions(cwirc_options INTERFACE LINUX)
  target_compile_options(cwirc_options INTERFACE -Wall -Wstrict-prototypes)
endif()

if(WIN32)
  set(PLATFORM_SRCS ${SRC}/win32/platform_win32.c ${SRC}/win32/ipc_win32.c)
  set(IO_SRCS ${SRC}/win32/sound_winmm.c ${SRC}/win32/serial_win32.c
              ${SRC}/win32/timer_win32.c ${SRC}/win32/usbkey_rawinput.c)
  set(GUI_SRCS ${SRC}/win32/gui_win32.c ${SRC}/xpm.c)
  set(PLATFORM_LIBS winmm)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)
  pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
  set(PLATFORM_SRCS ${SRC}/posix/platform_posix.c ${SRC}/posix/ipc_sysv.c)
  set(IO_SRCS ${SRC}/posix/sound_alsa.c ${SRC}/posix/serial_posix.c
              ${SRC}/posix/timer_posix.c ${SRC}/posix/usbkey_evdev.c)
  set(GUI_SRCS ${SRC}/posix/gui_gtk.c ${SRC}/xpm.c)
  set(PLATFORM_LIBS m)
endif()

# ---- The HexChat plugin : cwirc.dll / cwirc.so
add_library(cwirc MODULE
    ${SRC}/plugin.c ${SRC}/grid.c ${SRC}/propagation.c ${SRC}/cwframe.c
    ${PLATFORM_SRCS})
target_link_libraries(cwirc PRIVATE cwirc_options ${PLATFORM_LIBS})
set_target_properties(cwirc PROPERTIES PREFIX "" C_VISIBILITY_PRESET hidden)
add_dependencies(cwirc sounds)

# ---- The frontend : control panel, sound and key I/O
add_executable(${FRONTEND} WIN32
    ${SRC}/frontend.c ${SRC}/io.c ${SRC}/keyer.c ${SRC}/grid.c
    ${SRC}/propagation.c ${SRC}/cwsound.c ${SRC}/cwdecoder.c ${SRC}/cwframe.c
    ${SRC}/rcfile.c ${SRC}/extension.c
    ${PLATFORM_SRCS} ${IO_SRCS} ${GUI_SRCS})
target_include_directories(${FRONTEND} PRIVATE ${SRC}/res)
target_link_libraries(${FRONTEND} PRIVATE cwirc_options ${PLATFORM_LIBS})
add_dependencies(${FRONTEND} sounds)
if(WIN32)
  target_sources(${FRONTEND} PRIVATE ${SRC}/win32/cwirc.manifest
                                     ${SRC}/win32/frontend.rc)
  target_link_libraries(${FRONTEND} PRIVATE comctl32 hid)
  if(MSVC)
    # A GUI program (no console window) that still starts at main()
    target_link_options(${FRONTEND} PRIVATE /ENTRY:mainCRTStartup)
  endif()
else()
  target_link_libraries(${FRONTEND} PRIVATE PkgConfig::GTK3 PkgConfig::ALSA)
endif()

# ---- The practice sender extension
add_executable(cw_practice practice/cw_practice.c ${PLATFORM_SRCS})
target_link_libraries(cw_practice PRIVATE cwirc_options ${PLATFORM_LIBS})
if(WIN32)
  target_sources(cw_practice PRIVATE ${SRC}/win32/cwirc.manifest)
endif()

# ---- mIRC (and AdiIRC) : the same plugin, with the HexChat functions it uses
#      provided by src/mirc/mirc_host.c, driven by src/mirc/cwirc.mrc. It must
#      match the client : 32-bit for mIRC, 64-bit for 64-bit AdiIRC.
if(WIN32)
  add_library(cwirc_mirc MODULE
      ${SRC}/mirc/mirc_host.c ${SRC}/mirc/cwirc_mirc.def
      ${SRC}/plugin.c ${SRC}/grid.c ${SRC}/propagation.c ${SRC}/cwframe.c
      ${PLATFORM_SRCS})
  target_link_libraries(cwirc_mirc PRIVATE cwirc_options ${PLATFORM_LIBS})
  set_target_properties(cwirc_mirc PROPERTIES PREFIX "" OUTPUT_NAME cwirc
      LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/mirc
      RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/mirc
      # Its cwirc.lib / cwirc.exp too : in the build folder, they'd clash
      # with the HexChat plugin's when both link at once
      ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/mirc)
  add_dependencies(cwirc_mirc sounds)
endif()

# ---- Install
if(WIN32)
  # Laid out like HexChat's addons folder (%APPDATA%\HexChat\addons)
  install(TARGETS cwirc DESTINATION addons)
  install(TARGETS ${FRONTEND} DESTINATION addons/cwirc)
  install(TARGETS cw_practice DESTINATION addons/cwirc/extensions)
  # The mIRC package : everything in one folder
  install(TARGETS cwirc_mirc DESTINATION mirc)
  install(FILES ${SRC}/mirc/cwirc.mrc DESTINATION mirc)
  install(TARGETS ${FRONTEND} DESTINATION mirc)
  install(TARGETS cw_practice DESTINATION mirc/extensions)
else()
  install(TARGETS cwirc DESTINATION ${PLUGIN_INSTALL_DIRECTORY})
  install(TARGETS ${FRONTEND} DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(TARGETS cw_practice DESTINATION ${CMAKE_INSTALL_LIBDIR}/cwirc/extensions)
endif()

# ---- Windows installer (Inno Setup 6) : "cmake --build build --target installer"
#      makes CWirc-<version>-setup.exe in the build folder
if(WIN32)
  find_program(ISCC_EXE ISCC
    PATHS "$ENV{ProgramFiles\(x86\)}/Inno Setup 6" "$ENV{ProgramFiles}/Inno Setup 6"
          "$ENV{LOCALAPPDATA}/Programs/Inno Setup 6")
  # 32-bit mIRC needs the 32-bit mIRC files : the mirc folder of a 32-bit
  # build's install tree (cmake --install build-x86 --prefix dist-x86)
  set(CWIRC_MIRC32_DIR "" CACHE PATH
      "mirc folder of a 32-bit install tree, for the installer")
  if(ISCC_EXE)
    set(STAGE ${CMAKE_BINARY_DIR}/installer-stage)
    set(ISCC_MIRC32)
    if(CWIRC_MIRC32_DIR)
      file(TO_NATIVE_PATH "${CWIRC_MIRC32_DIR}" MIRC32_NATIVE)
      set(ISCC_MIRC32 "/DMirc32Dir=${MIRC32_NATIVE}")
    endif()
    add_custom_target(installer
      COMMAND ${CMAKE_COMMAND} --install ${CMAKE_BINARY_DIR} --prefix ${STAGE}
              --config $<CONFIG>
      COMMAND ${ISCC_EXE} /Q /DAppVersion=${PROJECT_VERSION}
              /DSrcDir=${CMAKE_SOURCE_DIR} /DDistDir=${STAGE} ${ISCC_MIRC32}
              /DOutDir=${CMAKE_BINARY_DIR} ${CMAKE_SOURCE_DIR}/installer/cwirc.iss
      DEPENDS cwirc ${FRONTEND} cw_practice
      COMMENT "Making the CWirc installer"
      VERBATIM)
  else()
    message(STATUS "Inno Setup 6 (ISCC) not found : no installer target")
  endif()
endif()

# ---- Test host : loads the plugin like HexChat does (see tests/hostsim.c)
option(CWIRC_BUILD_TESTS "Build the plugin test host" ON)
if(CWIRC_BUILD_TESTS)
  add_executable(cwirc_hostsim tests/hostsim.c)
  target_include_directories(cwirc_hostsim PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/hexchat)
  if(WIN32)
    target_link_libraries(cwirc_hostsim PRIVATE winmm)
    if(MSVC)
      target_compile_definitions(cwirc_hostsim PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
  else()
    # The plugin finds the hexchat_* functions in the host executable
    set_target_properties(cwirc_hostsim PROPERTIES ENABLE_EXPORTS ON)
    target_link_libraries(cwirc_hostsim PRIVATE ${CMAKE_DL_LIBS})
  endif()
endif()
