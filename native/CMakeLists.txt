# 3dnewland: Super Mario 3D Land on a Woohoo! Flight School-style runtime (no emulator). The game's code is the module
# the launcher builds from the player's dump (tools/nl/recomp/build_module.py); this program contains none of it.
#   cmake -S native -B build-native -G Ninja && cmake --build build-native
# Compilers: GCC or Clang (MinGW-w64 on Windows). Needs SDL2, Vulkan headers and loader, glslc.
cmake_minimum_required(VERSION 3.16)
project(nl_native C CXX ASM)
set(NL_NATIVE_VERSION "1.0.1b")   # the launcher shows it; the native code's module.json records it
# Where the launcher looks for newer releases (GitHub owner/repository; its releases must be public): their packages,
# as tools/package names them, update the installation in place (launcher.cpp)
set(NL_UPDATE_REPO "gminustwo/3DNewLand" CACHE STRING "GitHub repository whose releases the launcher offers as updates")
# Discord Rich Presence (runtime/nl/discord.cpp): the project's application on Discord's developer portal (empty: none),
# and its server's invite (the Discord buttons of the start screen and the settings' Game tab). Both are plain
# variables, not cache entries, so a build folder configured before they were set (with "") still gets them.
set(NL_DISCORD_APP_ID "1580288426840817666")
set(NL_DISCORD_INVITE "https://discord.gg/AxmxK2dmRR")
# Bug reports from the launcher (launcher.cpp, the bug reports section): the client ID of the project's GitHub App the
# player signs in to (GitHub's device sign-in; it opens issues on NL_UPDATE_REPO and makes the log's gist). Empty: the
# Report tab opens the repository's bug report form instead.
set(NL_REPORT_CLIENT_ID "" CACHE STRING "GitHub App client ID for the launcher's bug reports (empty: the web form)")
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# Paths in the builder's home folder stay out of the program: a dependency built from source there names its files in
# its assert messages (SDL's did: the AppImages through 2.2.0's first build held /home/<name>/.../SDL/src/...). Linux and
# macOS; Windows and Android builds take their dependencies from elsewhere.
if(NOT CMAKE_HOST_WIN32 AND NOT "$ENV{HOME}" STREQUAL "" AND NOT "$ENV{HOME}" STREQUAL "/" AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options("-ffile-prefix-map=$ENV{HOME}=~")
endif()

set(NL_AOT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../src/core/arm/nl_aot)
# The module is accepted only when it was compiled against the same aot_runtime.h (as src/core/CMakeLists.txt checks).
file(READ ${NL_AOT_DIR}/aot_runtime.h NL_AOT_RUNTIME_TEXT)
string(REPLACE "\r" "" NL_AOT_RUNTIME_TEXT "${NL_AOT_RUNTIME_TEXT}")
# On AArch64 (the Android app) aot_runtime.h's SSE intrinsics are a64/nl_sse_a64.h's: that header is part of the
# runtime the native code must match, as build_module.py --target android-arm64 hashes it.
set(NL_A64 OFF)
if (CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    set(NL_A64 ON)
    file(READ ${NL_AOT_DIR}/a64/nl_sse_a64.h NL_A64_TEXT)
    string(REPLACE "\r" "" NL_A64_TEXT "${NL_A64_TEXT}")
    string(APPEND NL_AOT_RUNTIME_TEXT "${NL_A64_TEXT}")
endif()
string(SHA256 NL_AOT_RUNTIME_SHA256 "${NL_AOT_RUNTIME_TEXT}")
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)   # inside the main build, src/core already depends on it
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NL_AOT_DIR}/aot_runtime.h)
endif()

find_package(Threads REQUIRED)
# The Switch (homebrew, an .nro run by Atmosphere's homebrew loader; devkitPro's Switch.cmake): no Vulkan there, so the
# renderer is OpenGL (Mesa, through SDL 2's EGL); the Vulkan code still compiles against the headers alone, its functions
# loaded at run time as on Android (none are found). NL_VULKAN_HEADERS: a folder holding vulkan/vulkan.h (the Vulkan SDK's
# Include).
if (NINTENDO_SWITCH)
    set(CMAKE_DL_LIBS "")   # (dlopen and dlsym are nx.c's)
    set(NL_VULKAN_HEADERS "$ENV{VULKAN_SDK}/Include" CACHE PATH "The Vulkan headers for the Switch build (a folder holding vulkan/vulkan.h)")
    if (NOT EXISTS ${NL_VULKAN_HEADERS}/vulkan/vulkan.h)
        message(FATAL_ERROR "3dnewland: the Switch build needs the Vulkan headers: NL_VULKAN_HEADERS (${NL_VULKAN_HEADERS})")
    endif()
    add_library(Vulkan::Headers INTERFACE IMPORTED)
    set_target_properties(Vulkan::Headers PROPERTIES INTERFACE_INCLUDE_DIRECTORIES ${NL_VULKAN_HEADERS})
    add_library(Vulkan::Vulkan ALIAS Vulkan::Headers)
else()
    find_package(Vulkan REQUIRED)
endif()
# Windows (MinGW): vulkan-1.dll delay-loaded, loaded at the first Vulkan call instead of when the program starts. A PC
# whose graphics have no Vulkan driver often has no vulkan-1.dll at all (Intel HD 4600, #57), and Windows then refused to
# start the program ("vulkan-1.dll was not found") before it could present with OpenGL. Without the DLL, SDL makes no
# Vulkan window and vk_open returns before any Vulkan call (video.c). The delay-load import library is made from the
# Vulkan import library's functions (dlltool; __delayLoadHelper2 is MinGW's libdelayimp). Elsewhere, linked as usual.
set(NL_VULKAN_LIB Vulkan::Vulkan)
if (WIN32 AND MINGW)
    execute_process(COMMAND ${CMAKE_NM} -g ${Vulkan_LIBRARY} OUTPUT_VARIABLE NL_VK_NM RESULT_VARIABLE NL_VK_R)
    string(REGEX MATCHALL "[ \t]T[ \t]vk[A-Za-z0-9_]+" NL_VK_SYMS "${NL_VK_NM}")
    if (NL_VK_R OR NOT NL_VK_SYMS)
        message(FATAL_ERROR "3dnewland: no Vulkan functions listed in ${Vulkan_LIBRARY} (${CMAKE_NM})")
    endif()
    list(TRANSFORM NL_VK_SYMS REPLACE "^[ \t]T[ \t]" "")
    list(REMOVE_DUPLICATES NL_VK_SYMS)
    list(JOIN NL_VK_SYMS "\n" NL_VK_DEF)
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/vulkan-1.def "LIBRARY vulkan-1.dll\nEXPORTS\n${NL_VK_DEF}\n")
    execute_process(COMMAND ${CMAKE_DLLTOOL} --input-def vulkan-1.def --dllname vulkan-1.dll --output-delaylib libvulkan-1-delay.a
                    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} RESULT_VARIABLE NL_VK_R)
    if (NL_VK_R)
        message(FATAL_ERROR "3dnewland: ${CMAKE_DLLTOOL} could not make vulkan-1.dll's delay-load library")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${Vulkan_LIBRARY})
    add_library(nl_vulkan_delay INTERFACE)
    target_link_libraries(nl_vulkan_delay INTERFACE Vulkan::Headers ${CMAKE_CURRENT_BINARY_DIR}/libvulkan-1-delay.a delayimp)
    set(NL_VULKAN_LIB nl_vulkan_delay)
endif()
# The Android app: Vulkan through volk (externals/volk), every Vulkan function a pointer loaded at run time (runtime/vk_load.c),
# from the system's libvulkan.so or from a GPU driver the player installed (libadrenotools, below). Elsewhere linked as above;
# -DNL_VOLK=ON takes the Android app's way on a PC (a check of it where the game can be run).
if (ANDROID OR NINTENDO_SWITCH)
    set(NL_VOLK_DEFAULT ON)
else()
    set(NL_VOLK_DEFAULT OFF)
endif()
option(NL_VOLK "Vulkan's functions loaded at run time (volk), not linked" ${NL_VOLK_DEFAULT})
if (NL_VOLK)
    set(NL_VULKAN_LIB Vulkan::Headers)
endif()
# SDL2 built from a source folder (static: nothing to ship), e.g. for an AppImage on a system without SDL2's headers
set(NL_SDL2_SOURCE "" CACHE PATH "Build SDL2 statically from this source folder instead of using the system's")
if (ANDROID AND NOT NL_SDL2_SOURCE)
    message(FATAL_ERROR "3dnewland: the Android app needs NL_SDL2_SOURCE (SDL 2's source; its Java side is the app's)")
endif()
if (NL_SDL2_SOURCE AND ANDROID AND NOT TARGET SDL2::SDL2)
    # Android: libSDL2.so beside the program's libmain.so, as SDL's Java side (SDLActivity) loads them
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_SDL2MAIN ON CACHE BOOL "" FORCE)
    add_subdirectory(${NL_SDL2_SOURCE} ${CMAKE_CURRENT_BINARY_DIR}/sdl2 EXCLUDE_FROM_ALL)
    add_library(SDL2::SDL2 ALIAS SDL2)
elseif (NL_SDL2_SOURCE AND NOT TARGET SDL2::SDL2)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_SDL2MAIN ON CACHE BOOL "" FORCE)
    set(SDL_STATIC_PIC ON CACHE BOOL "" FORCE)
    add_subdirectory(${NL_SDL2_SOURCE} ${CMAKE_CURRENT_BINARY_DIR}/sdl2 EXCLUDE_FROM_ALL)
    add_library(SDL2::SDL2 ALIAS SDL2-static)
endif()
if (NINTENDO_SWITCH AND NOT TARGET SDL2::SDL2)
    # devkitPro's SDL 2 (switch-sdl2), with Mesa's EGL and OpenGL for its windows
    add_library(SDL2::SDL2 INTERFACE IMPORTED)
    set_target_properties(SDL2::SDL2 PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES ${DEVKITPRO}/portlibs/switch/include/SDL2
        INTERFACE_LINK_LIBRARIES "${DEVKITPRO}/portlibs/switch/lib/libSDL2.a;${DEVKITPRO}/portlibs/switch/lib/libEGL.a;${DEVKITPRO}/portlibs/switch/lib/libglapi.a;${DEVKITPRO}/portlibs/switch/lib/libdrm_nouveau.a;stdc++")
endif()
if (NOT TARGET SDL2::SDL2)   # inside the main build the system SDL2 may already be found
    find_package(SDL2 REQUIRED)
endif()
if (ANDROID AND NOT GLSLC)   # the Android app: the NDK's own (shader-tools/<host>/glslc)
    file(GLOB NL_NDK_GLSLC ${ANDROID_NDK}/shader-tools/*/glslc ${ANDROID_NDK}/shader-tools/*/glslc.exe)
    if (NL_NDK_GLSLC)
        list(GET NL_NDK_GLSLC 0 NL_NDK_GLSLC)
        set(GLSLC ${NL_NDK_GLSLC} CACHE FILEPATH "glslc")
    endif()
endif()
find_program(GLSLC glslc)
if (NOT GLSLC)
    # glslangValidator instead (Linux build environments often have only glslang-tools): SPIR-V, then the same C
    # initializer glslc -mfmt=c writes (cmake/spv2inc.cmake)
    find_program(GLSLANG glslangValidator REQUIRED)
endif()

set(SH ${CMAKE_CURRENT_SOURCE_DIR}/runtime/shaders)
set(SHO ${CMAKE_CURRENT_BINARY_DIR}/shaders)
# out: the .inc name; src: the shader; env: the Vulkan version it is for (vulkan1.3, vulkan1.1); extra: defines
function(nl_shader out src env)
  if (GLSLC)
    add_custom_command(OUTPUT ${SHO}/${out}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${SHO}
      COMMAND ${GLSLC} --target-env=${env} -O ${ARGN} -mfmt=c -o ${SHO}/${out} ${SH}/${src}
      DEPENDS ${SH}/${src} ${SH}/fsr/ffx_a.h ${SH}/fsr/ffx_fsr1.h)
  else()
    add_custom_command(OUTPUT ${SHO}/${out}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${SHO}
      COMMAND ${GLSLANG} -V --target-env ${env} ${ARGN} -o ${SHO}/${out}.spv ${SH}/${src}
      COMMAND ${CMAKE_COMMAND} -DIN=${SHO}/${out}.spv -DOUT=${SHO}/${out} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/spv2inc.cmake
      DEPENDS ${SH}/${src} ${SH}/fsr/ffx_a.h ${SH}/fsr/ffx_fsr1.h ${CMAKE_CURRENT_SOURCE_DIR}/cmake/spv2inc.cmake)
  endif()
endfunction()
# The PICA renderer's shaders twice: for Vulkan 1.3 (SPIR-V 1.6; pica.frag's discard becomes a demote to helper
# invocation) and for the Vulkan 1.1 mode (SPIR-V 1.3, *.11.inc; runtime/vk_rp.h). The presenter's are the same for both
# (SPIR-V 1.3: they use nothing newer).
# On Macs pica.frag's generic pipeline makes its selections with selects (pica.frag GENERIC_SELECTS: Apple's GPUs ran it
# about 13 times as long as a specialized pipeline); elsewhere its SPIR-V is as before.
if (APPLE)
  set(NL_FRAG_DEFS -DGENERIC_SELECTS)
else()
  set(NL_FRAG_DEFS "")
endif()
foreach(sh pica.vert pica_vs.vert)
  nl_shader(${sh}.inc ${sh} vulkan1.3)
  nl_shader(${sh}.11.inc ${sh} vulkan1.1)
endforeach()
nl_shader(pica.frag.inc pica.frag vulkan1.3 ${NL_FRAG_DEFS})
nl_shader(pica.frag.11.inc pica.frag vulkan1.1 ${NL_FRAG_DEFS})
nl_shader(pica_nd.frag.inc pica.frag vulkan1.3 -DNO_FRAG_DEPTH ${NL_FRAG_DEFS})
nl_shader(pica_nd.frag.11.inc pica.frag vulkan1.1 -DNO_FRAG_DEPTH ${NL_FRAG_DEFS})
nl_shader(pica_simple.frag.inc pica_simple.frag vulkan1.1)   # PWR_VK_DBG=simplefs (a GPU cost test), for both modes
foreach(sh present.vert present.frag fsr_easu.frag fsr_rcas.frag nl.vert nl.frag hdr.frag)
  nl_shader(${sh}.inc ${sh} vulkan1.1)
endforeach()

# OpenGL 3.3 (runtime/video_gl.c, pica_gl.c, gl_load.c): presentation and the PICA renderer where Vulkan has no 1.3 device
# (--renderer=auto, or opengl), with the shaders as GLSL text (cmake/glsl2inc.cmake) the driver compiles. Windows and Linux.
if (WIN32 OR NINTENDO_SWITCH OR (UNIX AND NOT APPLE AND NOT ANDROID))
    set(NL_OPENGL_DEFAULT ON)
else()
    set(NL_OPENGL_DEFAULT OFF)
endif()
option(NL_OPENGL "OpenGL presentation as well as Vulkan's" ${NL_OPENGL_DEFAULT})
set(NL_GL_SOURCES "")
if (NL_OPENGL)
    foreach(sh present.vert present.frag nl.vert nl.frag fsr_easu.frag fsr_rcas.frag pica.vert pica.frag pica_vs.vert)
        add_custom_command(OUTPUT ${SHO}/${sh}.glsl.inc
          COMMAND ${CMAKE_COMMAND} -E make_directory ${SHO}
          COMMAND ${CMAKE_COMMAND} -DIN=${SH}/${sh} -DOUT=${SHO}/${sh}.glsl.inc -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/glsl2inc.cmake
          DEPENDS ${SH}/${sh} ${SH}/fsr/ffx_a.h ${SH}/fsr/ffx_fsr1.h ${CMAKE_CURRENT_SOURCE_DIR}/cmake/glsl2inc.cmake)
        list(APPEND NL_GL_SOURCES ${SHO}/${sh}.glsl.inc)
    endforeach()
    list(APPEND NL_GL_SOURCES runtime/video_gl.c runtime/gl_load.c runtime/pica_gl.c)
else()   # pica.frag's text alone: runtime/pica_fsgen.c compiles it per material (phones)
    add_custom_command(OUTPUT ${SHO}/pica.frag.glsl.inc
      COMMAND ${CMAKE_COMMAND} -E make_directory ${SHO}
      COMMAND ${CMAKE_COMMAND} -DIN=${SH}/pica.frag -DOUT=${SHO}/pica.frag.glsl.inc -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/glsl2inc.cmake
      DEPENDS ${SH}/pica.frag ${CMAKE_CURRENT_SOURCE_DIR}/cmake/glsl2inc.cmake)
    set(NL_GL_SOURCES ${SHO}/pica.frag.glsl.inc)
endif()

set(NL_NATIVE_SOURCES
  runtime/main.c runtime/frame_interp.c runtime/kernel.c runtime/services.c runtime/sysdata.c runtime/fs.c runtime/dump.c runtime/gsp.c runtime/pica.c runtime/video.c
  runtime/dsp.c runtime/pica_sw.c runtime/input.c runtime/pica_vk.c runtime/pica_vsgen.c runtime/pica_fsgen.c runtime/runtime.c
  runtime/stubs.c runtime/interp.c runtime/interp_full.c runtime/dispatch.cpp runtime/state.c runtime/vk_push.c runtime/vk_rp.c runtime/vk_diag.c
  runtime/log.c runtime/release.c runtime/soc.c runtime/step.c runtime/netrelay.cpp runtime/nl/coop_net.c
  runtime/nl/settings.cpp runtime/nl/patches.cpp runtime/nl/gx_trace.cpp runtime/nl/screen.cpp runtime/nl/font_glyphs.cpp runtime/nl/cheats.cpp runtime/nl/camera_fov.cpp runtime/nl/camera_lock.cpp runtime/nl/rumble.cpp runtime/nl/touch_controls.cpp runtime/nl/draw_lists.cpp runtime/nl/glyphs.cpp
  runtime/nl/textures.cpp runtime/nl/world_files.cpp runtime/nl/world_hud.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../src/common/cityhash.cpp
  runtime/nl/ini.cpp runtime/nl/user_move.cpp runtime/nl/mods.cpp runtime/nl/patch.cpp runtime/nl/layered_fs.cpp runtime/nl/overlay_host.cpp
  runtime/nl/music.cpp runtime/nl/music_decoders.c
  runtime/nl/launcher.cpp runtime/nl/discord.cpp runtime/nl/coop.cpp
  runtime/nl/save_sync.cpp runtime/recomp_saves/recomp_saves_client.cpp runtime/recomp_saves/recomp_saves_sync.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../src/nl/overlay.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../src/nl/menu_look.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../src/nl/menu_rows.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../src/nl/menu_settings.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../src/nl/menu_start.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../src/nl/menu_files.S
  ${SHO}/pica.vert.inc ${SHO}/pica_vs.vert.inc ${SHO}/pica.frag.inc
  ${SHO}/present.vert.inc ${SHO}/present.frag.inc
  ${SHO}/fsr_easu.frag.inc ${SHO}/fsr_rcas.frag.inc ${SHO}/pica_nd.frag.inc ${SHO}/nl.vert.inc ${SHO}/nl.frag.inc
  ${SHO}/hdr.frag.inc ${SHO}/pica.vert.11.inc ${SHO}/pica_vs.vert.11.inc ${SHO}/pica.frag.11.inc ${SHO}/pica_nd.frag.11.inc ${SHO}/pica_simple.frag.inc
  ${NL_GL_SOURCES})
if (ANDROID)
    # The Android app (native/android): this program as libmain.so, which SDL's Java side loads and runs (SDL_main);
    # runtime/android.c is what it asks of the app's Java side (NlActivity)
    add_library(3dnewland SHARED ${NL_NATIVE_SOURCES} runtime/android.c)
    set_target_properties(3dnewland PROPERTIES OUTPUT_NAME main)
    target_link_libraries(3dnewland PRIVATE android log)
    # its own functions and variables without a table lookup for each use (the game's library still finds them)
    target_link_options(3dnewland PRIVATE "LINKER:-Bsymbolic")
elseif (NINTENDO_SWITCH)
    # The Switch: 3dnewland.nro, which Atmosphere's homebrew menu starts (runtime/nx.c: the user folder beside it,
    # the native code built on a PC for Android loaded as it is, the start again with other arguments for Play)
    add_executable(3dnewland ${NL_NATIVE_SOURCES} runtime/nx.c)
    target_compile_options(3dnewland PRIVATE -ffp-contract=off)
    # every thread may run on each of the program's cores (nx.c __wrap_pthread_create)
    # (--wrap=rename: over a file that is there, which the Switch's own refuses: nx.c __wrap_rename)
    target_link_options(3dnewland PRIVATE "LINKER:--wrap=pthread_create" "LINKER:--wrap=rename" "LINKER:--wrap=fchmod" "LINKER:--wrap=chmod")
    # OpenGL contexts that share their objects: devkitPro's EGL drops eglCreateContext's share_context (nx.c)
    target_link_options(3dnewland PRIVATE "LINKER:--wrap=st_create_context")
    # its RomFS: the open-source 3DS system data (externals/open_source_archives), romfs:/sysdata/ (SDL's base path)
    foreach(f mii.app.romfs bad_word_list.app.romfs shared_font.app.romfs)
        configure_file(${CMAKE_CURRENT_SOURCE_DIR}/../externals/open_source_archives/${f} ${CMAKE_BINARY_DIR}/romfs/sysdata/${f} COPYONLY)
    endforeach()
    nx_generate_nacp(OUTPUT 3dnewland.nacp NAME "3DNewLand" AUTHOR "gminustwo" VERSION "${NL_NATIVE_VERSION}")
    nx_create_nro(3dnewland NACP 3dnewland.nacp ROMFS ${CMAKE_BINARY_DIR}/romfs)
else()
    add_executable(3dnewland ${NL_NATIVE_SOURCES})
    # The open-source 3DS system data (externals/open_source_archives: the Mii data, the bad word list, the system font)
    # in sysdata/ beside the program, where the packages put them (sysdata.c looks there after the player's user/sysdata/)
    foreach(f mii.app.romfs bad_word_list.app.romfs shared_font.app.romfs)
        configure_file(${CMAKE_CURRENT_SOURCE_DIR}/../externals/open_source_archives/${f} ${CMAKE_BINARY_DIR}/sysdata/${f} COPYONLY)
    endforeach()
endif()
# The guest's floating point as the 3DS computes it, and the same on every computer (online co-op compares the games'
# memory): no fused multiply-adds anywhere, which AArch64 compilers make by default (clang on macOS too)
target_compile_options(3dnewland PRIVATE -ffp-contract=off)
if (NL_VOLK)
    # Every source sees volk's function pointers in place of the Vulkan library's functions (a later vulkan.h adds
    # nothing); vk_load.c loads them, and Vulkan 1.3's from the device under their extensions' names where needed
    set(NL_VOLK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../externals/volk)
    target_sources(3dnewland PRIVATE ${NL_VOLK_DIR}/volk.c runtime/vk_load.c)
    target_include_directories(3dnewland PRIVATE ${NL_VOLK_DIR})
    target_compile_definitions(3dnewland PRIVATE NL_VOLK VK_NO_PROTOTYPES NL_VK13_FROM_DEVICE)
    target_compile_options(3dnewland PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:SHELL:-include ${NL_VOLK_DIR}/volk.h>")
elseif (ANDROID OR WIN32)
    # Vulkan 1.3's functions from the device, not the Vulkan library (runtime/vk13_load.c): Android's has none of them,
    # and Windows' may be older than 1.3, where the program must still start (and render on the CPU)
    target_sources(3dnewland PRIVATE runtime/vk13_load.c)
    target_compile_definitions(3dnewland PRIVATE NL_VK13_FROM_DEVICE)
endif()
if (ANDROID AND NL_ANDROID_TOOLS)
    # The app's own build tools (tools/package/android_tools.sh, native/android/app): which version of the decompiled code
    # they build with, for the launcher (native code with another one is built again)
    file(STRINGS ${NL_ANDROID_TOOLS}/decomp.txt NL_ANDROID_DECOMP LIMIT_COUNT 1)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NL_ANDROID_TOOLS}/decomp.txt)
    target_compile_definitions(3dnewland PRIVATE NL_ANDROID_DECOMP="${NL_ANDROID_DECOMP}")
endif()
if (ANDROID)
    # libadrenotools (externals/libadrenotools, BSD 2-Clause): a GPU driver the player installed (an Adreno driver package,
    # as Azahar and Eden take them: Mesa's Turnip and the like) loaded in place of the phone's own. Its loader is a library
    # of its own, which vk_load.c opens only for such a driver: liblinkernsbypass, inside it, patches the system's linker
    # as it loads. Its two hooks keep the names it opens them by (libhook_impl.so, libmain_hook.so), beside libmain.so
    # in the app's native library folder (the app is packaged with its libraries unpacked: native/android/app).
    set(NL_ADRENOTOOLS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../externals/libadrenotools)
    add_library(nl_linkernsbypass STATIC ${NL_ADRENOTOOLS_DIR}/lib/linkernsbypass/android_linker_ns.cpp
                ${NL_ADRENOTOOLS_DIR}/lib/linkernsbypass/elf_soname_patcher.cpp)
    set_target_properties(nl_linkernsbypass PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(nl_linkernsbypass PUBLIC ${NL_ADRENOTOOLS_DIR}/lib/linkernsbypass)
    target_link_libraries(nl_linkernsbypass PUBLIC android dl log)
    add_library(nl_adrenotools SHARED ${NL_ADRENOTOOLS_DIR}/src/driver.cpp)
    target_include_directories(nl_adrenotools PRIVATE ${NL_ADRENOTOOLS_DIR}/include)
    target_link_libraries(nl_adrenotools PRIVATE nl_linkernsbypass)
    # (their static C++ runtime and liblinkernsbypass kept to themselves: only their own functions are seen)
    target_link_options(nl_adrenotools PRIVATE "LINKER:--exclude-libs,ALL")
    add_library(nl_hook_impl SHARED ${NL_ADRENOTOOLS_DIR}/src/hook/hook_impl.cpp)
    set_target_properties(nl_hook_impl PROPERTIES OUTPUT_NAME hook_impl CXX_VISIBILITY_PRESET hidden)
    target_include_directories(nl_hook_impl PRIVATE ${NL_ADRENOTOOLS_DIR}/include)
    target_link_libraries(nl_hook_impl PRIVATE nl_linkernsbypass)
    target_link_options(nl_hook_impl PRIVATE "LINKER:--exclude-libs,ALL")
    add_library(nl_main_hook SHARED ${NL_ADRENOTOOLS_DIR}/src/hook/main_hook.c)
    set_target_properties(nl_main_hook PROPERTIES OUTPUT_NAME main_hook)
    target_link_options(nl_main_hook PRIVATE "LINKER:-z,global")
    target_link_libraries(nl_main_hook PRIVATE nl_hook_impl)
    add_dependencies(3dnewland nl_adrenotools nl_hook_impl nl_main_hook)
endif()
if (NL_A64)
    target_include_directories(3dnewland BEFORE PRIVATE ${NL_AOT_DIR}/a64)   # <emmintrin.h>, <xmmintrin.h>
endif()
# Samus Returns' features share src/nl's headers with the emulator-based build (nl/compat: the types they use).
target_include_directories(3dnewland PRIVATE runtime/nl/compat runtime ${SHO} ${NL_AOT_DIR}
                           ${CMAKE_CURRENT_SOURCE_DIR}/../src)
# The music mods' decoders (runtime/nl/music.cpp; externals/audio-decoders, unmodified: their warnings left out)
target_include_directories(3dnewland PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../externals/audio-decoders)
set_source_files_properties(runtime/nl/music_decoders.c PROPERTIES COMPILE_OPTIONS "-w")
# The menu's icon and letters (Inter, externals/inter, OFL) inside the program, by paths from the repository's folder
set(NL_MENU_FILES tools/package/3dnewland.png externals/inter/Inter-Regular.ttf externals/inter/Inter-SemiBold.ttf externals/inter/Inter-Bold.ttf)
list(TRANSFORM NL_MENU_FILES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/../")
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/../src/nl/menu_files.S PROPERTIES
                            INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/.." OBJECT_DEPENDS "${NL_MENU_FILES}")
target_compile_definitions(3dnewland PRIVATE _FILE_OFFSET_BITS=64 NL_AOT_RUNTIME_SHA256="${NL_AOT_RUNTIME_SHA256}" NL_NATIVE
                           NL_NATIVE_VERSION="${NL_NATIVE_VERSION}" NL_UPDATE_REPO="${NL_UPDATE_REPO}")
# Only the two files that use them, so changing an ID rebuilds those two and not the whole game
set_source_files_properties(runtime/nl/launcher.cpp runtime/nl/discord.cpp PROPERTIES COMPILE_DEFINITIONS
                            "NL_DISCORD_APP_ID=\"${NL_DISCORD_APP_ID}\";NL_DISCORD_INVITE=\"${NL_DISCORD_INVITE}\";NL_REPORT_CLIENT_ID=\"${NL_REPORT_CLIENT_ID}\"")
# The log's first line names the build's commit and date (runtime/log.c): build_info.h, brought up to date before each build
add_custom_target(nl-build-info
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR}/.. -DOUT=${CMAKE_CURRENT_BINARY_DIR}/build_info.h
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/build_info.cmake
    BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/build_info.h VERBATIM)
add_dependencies(3dnewland nl-build-info)
target_include_directories(3dnewland PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
# Saved vertex shaders (pwr_shaders.bin) stay valid while their generator is the same: its source's hash, not the build time
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/runtime/pica_vsgen.c NL_VSGEN_TEXT)
string(REPLACE "\r" "" NL_VSGEN_TEXT "${NL_VSGEN_TEXT}")
# phones' translations (PWR_VSGEN_FIXED) go by the whole text, the others' by the text without the lines that are only for
# phones (they end in "//P"), so that a change to those leaves the others' saved shaders valid
string(SHA256 NL_VSGEN_PHONES_SHA256 "${NL_VSGEN_TEXT}")
string(REGEX REPLACE "[^\n]*//P\n" "" NL_VSGEN_TEXT "${NL_VSGEN_TEXT}")
string(SHA256 NL_VSGEN_SHA256 "${NL_VSGEN_TEXT}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/runtime/pica_vsgen.c)
set_source_files_properties(runtime/pica_vsgen.c PROPERTIES COMPILE_DEFINITIONS "NL_VSGEN_SHA256=\"${NL_VSGEN_SHA256}\";NL_VSGEN_PHONES_SHA256=\"${NL_VSGEN_PHONES_SHA256}\"")
# The USA release's game code comes from the decompiled source in decomp/: tools/nl/decomp.py compiles it into decomp.bin,
# beside the recompiler, which builds the player's code from it (and from the player's dump, what it lacks). It needs Python
# and a recent clang with the ARM target; a file made from the same sources on another machine is taken as it is.
set(NL_DECOMP "auto" CACHE STRING "auto: decomp/ if this machine can; ON: an error if it can't; OFF: only recompiled code")
set(NL_DECOMP_BIN ${CMAKE_CURRENT_SOURCE_DIR}/../tools/nl/recomp/decomp.bin)
if(NL_DECOMP STREQUAL "OFF")
    file(REMOVE ${NL_DECOMP_BIN} ${NL_DECOMP_BIN}.sum)
elseif(NOT CMAKE_CROSSCOMPILING)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        file(GLOB_RECURSE NL_DECOMP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../decomp/src/* ${CMAKE_CURRENT_SOURCE_DIR}/../decomp/include/*
             ${CMAKE_CURRENT_SOURCE_DIR}/../decomp/config/*)
        set(NL_DECOMP_ARGS "")
        if(NL_DECOMP STREQUAL "auto")
            set(NL_DECOMP_ARGS --auto)
        endif()
        add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/decomp.stamp
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../tools/nl/decomp.py --work ${CMAKE_CURRENT_BINARY_DIR}/decomp ${NL_DECOMP_ARGS}
            COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_CURRENT_BINARY_DIR}/decomp.stamp
            DEPENDS ${NL_DECOMP_SOURCES} ${CMAKE_CURRENT_SOURCE_DIR}/../tools/nl/decomp.py ${CMAKE_CURRENT_SOURCE_DIR}/../tools/nl/decomp_keep.txt
            COMMENT "The decompiled game code" VERBATIM)
        add_custom_target(nl-decomp ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/decomp.stamp)
    elseif(NOT NL_DECOMP STREQUAL "auto")
        message(FATAL_ERROR "NL_DECOMP: needs Python 3")
    else()
        message(STATUS "3dnewland: no Python 3, the game's code is recompiled only")
    endif()
endif()
# The settings overlay is the emulator-based build's (src/nl/overlay.cpp) on Dear ImGui (externals/nl-imgui, unmodified
# upstream, MIT), its Vulkan functions loaded at run time as there.
set(NL_IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../externals/nl-imgui)
add_library(nl_native_imgui STATIC ${NL_IMGUI_DIR}/imgui.cpp ${NL_IMGUI_DIR}/imgui_draw.cpp ${NL_IMGUI_DIR}/imgui_tables.cpp
            ${NL_IMGUI_DIR}/imgui_widgets.cpp ${NL_IMGUI_DIR}/backends/imgui_impl_vulkan.cpp)
target_include_directories(nl_native_imgui SYSTEM PUBLIC ${NL_IMGUI_DIR})
target_compile_definitions(nl_native_imgui PUBLIC IMGUI_IMPL_VULKAN_NO_PROTOTYPES)
target_link_libraries(nl_native_imgui PUBLIC ${NL_VULKAN_LIB})
if (NL_OPENGL)   # its loader opens the system's OpenGL library itself
    target_sources(nl_native_imgui PRIVATE ${NL_IMGUI_DIR}/backends/imgui_impl_opengl3.cpp)
    target_link_libraries(nl_native_imgui PUBLIC ${CMAKE_DL_LIBS})
    target_compile_definitions(3dnewland PRIVATE NL_OPENGL)
endif()
if (NINTENDO_SWITCH)   # what the Switch's C library lacks (runtime/switch/include: dlfcn.h, implemented in nx.c)
    target_include_directories(nl_native_imgui BEFORE PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/runtime/switch/include)
    target_compile_definitions(nl_native_imgui PRIVATE IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS)   # (no other programs to open)
endif()
target_link_libraries(3dnewland PRIVATE nl_native_imgui)
target_compile_options(3dnewland PRIVATE $<$<COMPILE_LANGUAGE:C>:-Wno-unused-result>)
target_link_libraries(3dnewland PRIVATE Threads::Threads ${NL_VULKAN_LIB} SDL2::SDL2 m ${CMAKE_DL_LIBS})
# zstd's decoder, for compressed game files (.zcci, .zcxi: runtime/dump.c): built statically from a zstd source folder
# (NL_ZSTD_SOURCE: the emulator-based build's externals/zstd; the Linux release, whose build system has no zstd
# headers), else the system's libzstd (MSYS2: mingw-w64-ucrt-x86_64-zstd; Linux: libzstd-dev)
set(NL_ZSTD_SOURCE "" CACHE PATH "Build zstd's decoder statically from this source folder instead of using the system's")
if (NL_ZSTD_SOURCE)
    file(GLOB NL_ZSTD_FILES ${NL_ZSTD_SOURCE}/lib/common/*.c ${NL_ZSTD_SOURCE}/lib/decompress/*.c)
    add_library(nl_zstd STATIC ${NL_ZSTD_FILES})
    target_include_directories(nl_zstd SYSTEM PUBLIC ${NL_ZSTD_SOURCE}/lib)
    target_compile_definitions(nl_zstd PRIVATE ZSTD_DISABLE_ASM ZSTD_LEGACY_SUPPORT=0 XXH_NAMESPACE=ZSTD_)
    set_target_properties(nl_zstd PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(3dnewland PRIVATE nl_zstd)
else()
    find_path(NL_ZSTD_INCLUDE zstd.h)
    find_library(NL_ZSTD_LIBRARY NAMES zstd)
    if (NOT NL_ZSTD_INCLUDE OR NOT NL_ZSTD_LIBRARY)
        message(FATAL_ERROR "3dnewland: zstd is needed (libzstd, or NL_ZSTD_SOURCE=<a zstd source folder>)")
    endif()
    target_include_directories(3dnewland SYSTEM PRIVATE ${NL_ZSTD_INCLUDE})
    target_link_libraries(3dnewland PRIVATE ${NL_ZSTD_LIBRARY})
endif()
# Save states are compressed with zlib when it is there (it comes with libpng)
find_package(ZLIB)
if (ZLIB_FOUND)
    target_compile_definitions(3dnewland PRIVATE NL_HAVE_ZLIB)
    target_link_libraries(3dnewland PRIVATE ZLIB::ZLIB)
endif()
# Texture packs need libpng (MSYS2: mingw-w64-ucrt-x86_64-libpng; Linux: libpng-dev); without it they are left out.
# NL_PNG_SOURCE: built statically from a libpng source folder (the Android app, whose NDK has zlib but no libpng)
set(NL_PNG_SOURCE "" CACHE PATH "Build libpng statically from this source folder instead of using the system's")
if (NL_PNG_SOURCE AND ZLIB_FOUND AND NOT TARGET PNG::PNG)
    set(PNG_SHARED OFF CACHE BOOL "" FORCE)
    set(PNG_STATIC ON CACHE BOOL "" FORCE)
    set(PNG_TESTS OFF CACHE BOOL "" FORCE)
    set(PNG_TOOLS OFF CACHE BOOL "" FORCE)
    set(PNG_FRAMEWORK OFF CACHE BOOL "" FORCE)
    set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
    add_subdirectory(${NL_PNG_SOURCE} ${CMAKE_CURRENT_BINARY_DIR}/libpng EXCLUDE_FROM_ALL)
    set_target_properties(png_static PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(png_static PUBLIC ${NL_PNG_SOURCE} ${CMAKE_CURRENT_BINARY_DIR}/libpng)
    add_library(PNG::PNG ALIAS png_static)
    set(PNG_FOUND TRUE)
else()
    find_package(PNG)
endif()
if (PNG_FOUND)
    target_compile_definitions(3dnewland PRIVATE NL_HAVE_PNG)
    target_link_libraries(3dnewland PRIVATE PNG::PNG)
else()
    message(STATUS "3dnewland: no libpng, texture packs are left out")
endif()
# Linux: the bottom screen on a panel the compositor leases (drm-lease-v1: a dual-screen handheld's second panel in
# gamescope), runtime/second_display_lease.c and runtime/drm_lease (Azahar's code, GPLv2 or later). Needs wayland-scanner
# and the wayland-client and libdrm headers to build (Debian: libwayland-dev, libwayland-bin, libdrm-dev; Fedora:
# wayland-devel, libdrm-devel). Both libraries are opened when the game runs, so the program
# still starts where they are missing. Without the headers it is left out.
if (UNIX AND NOT APPLE AND NOT ANDROID AND NOT NINTENDO_SWITCH)
    find_package(PkgConfig)
    if (PKG_CONFIG_FOUND)
        pkg_check_modules(NL_LEASE_DEPS wayland-client libdrm)
    endif()
    find_program(NL_WAYLAND_SCANNER wayland-scanner)
    if (NL_LEASE_DEPS_FOUND AND NL_WAYLAND_SCANNER)
        set(NL_LEASE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/runtime/drm_lease)
        set(NL_LEASE_GEN ${CMAKE_CURRENT_BINARY_DIR}/drm_lease)
        file(MAKE_DIRECTORY ${NL_LEASE_GEN})
        add_custom_command(OUTPUT ${NL_LEASE_GEN}/drm-lease-v1-client-protocol.h
            COMMAND ${NL_WAYLAND_SCANNER} client-header ${NL_LEASE_DIR}/drm-lease-v1.xml ${NL_LEASE_GEN}/drm-lease-v1-client-protocol.h
            DEPENDS ${NL_LEASE_DIR}/drm-lease-v1.xml)
        add_custom_command(OUTPUT ${NL_LEASE_GEN}/drm-lease-v1-protocol.c
            COMMAND ${NL_WAYLAND_SCANNER} private-code ${NL_LEASE_DIR}/drm-lease-v1.xml ${NL_LEASE_GEN}/drm-lease-v1-protocol.c
            DEPENDS ${NL_LEASE_DIR}/drm-lease-v1.xml)
        target_sources(3dnewland PRIVATE runtime/second_display_lease.c
            ${NL_LEASE_DIR}/drm_display_surface.cpp ${NL_LEASE_DIR}/drm_lease_client.cpp ${NL_LEASE_DIR}/drm_lease_dl.cpp
            ${NL_LEASE_DIR}/drm_lease_touch.cpp ${NL_LEASE_DIR}/drm_lease_window.cpp
            ${NL_LEASE_GEN}/drm-lease-v1-client-protocol.h ${NL_LEASE_GEN}/drm-lease-v1-protocol.c)
        target_include_directories(3dnewland PRIVATE ${NL_LEASE_GEN})
        target_include_directories(3dnewland SYSTEM PRIVATE ${NL_LEASE_DEPS_INCLUDE_DIRS})
        target_compile_definitions(3dnewland PRIVATE NL_DRM_LEASE)
    else()
        message(STATUS "3dnewland: no wayland-scanner, wayland-client or libdrm headers, the leased second display is left out")
    endif()
endif()
if(WIN32)
  enable_language(RC)
  if(MINGW AND CMAKE_HOST_WIN32)
    set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} --preprocessor=gcc --preprocessor-arg=-E --preprocessor-arg=-xc --preprocessor-arg=-DRC_INVOKED")
  endif()
  target_sources(3dnewland PRIVATE runtime/win/pwr.rc runtime/win/hdr_win.c)
  set_source_files_properties(runtime/win/pwr.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/runtime/win/pwr.manifest;${CMAKE_CURRENT_SOURCE_DIR}/runtime/win/3dnewland.ico")
  target_link_libraries(3dnewland PRIVATE winmm shell32 dxgi dwmapi comdlg32 ole32 uuid ws2_32)   # ws2_32: soc.c   # ole32, uuid: the folder dialog
  # a window program: no console opens with it (the launcher logs to user/launcher.log, the game to the file it is given)
  set_target_properties(3dnewland PROPERTIES WIN32_EXECUTABLE TRUE)
  # the name, version and source both programs carry (version.rc.in; "0.2.3a" is 0,2,3,0 as a number)
  string(REGEX REPLACE "^([0-9]+)[.]([0-9]+)[.]([0-9]+).*$" "\\1,\\2,\\3,0" NL_VERSION_COMMAS "${NL_NATIVE_VERSION}")
  set(NL_RC_FILE "3dnewland")
  set(NL_RC_DESCRIPTION "3DNewLand")
  configure_file(runtime/win/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/version.rc @ONLY)
  target_sources(3dnewland PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/version.rc)
  set(NL_RC_FILE "3dnewland-direct")
  set(NL_RC_DESCRIPTION "3DNewLand (starts the game without the launcher)")
  configure_file(runtime/win/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/direct/version.rc @ONLY)
  # 3dnewland-direct.exe (runtime/win/direct.c): the game without the launcher, beside the program in the release's zip
  # (tools/package/windows.py). Until 0.2.2 it was also inside 3dnewland.exe, which wrote it out when it was missing: a
  # program that carries another and writes it is what virus scanners look for (#64). Windows' libraries only.
  add_executable(3dnewland-direct WIN32 runtime/win/direct.c runtime/win/direct.rc ${CMAKE_CURRENT_BINARY_DIR}/direct/version.rc)
  set_target_properties(3dnewland-direct PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/direct)
  set_source_files_properties(runtime/win/direct.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/runtime/win/pwr.manifest;${CMAKE_CURRENT_SOURCE_DIR}/runtime/win/3dnewland.ico")
  target_link_options(3dnewland-direct PRIVATE -static -s)
  add_dependencies(3dnewland 3dnewland-direct)
endif()

# Online co-op (runtime/nl/coop_net.c, netrelay.cpp): libdatachannel over Mbed TLS, static, built by tools/build_netdeps.sh
# into NL_NETDEPS. Without them the program still builds: online play is left out (the menu says so).
set(NL_NETDEPS "" CACHE STRING "tools/build_netdeps.sh's prefix: online co-op (empty: left out)")
get_filename_component(NL_NETDEPS "${NL_NETDEPS}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}/..")   # (a relative one: from the repository)
if(NL_NETDEPS AND EXISTS "${NL_NETDEPS}/lib/libdatachannel.a")
  set_source_files_properties(runtime/netrelay.cpp PROPERTIES COMPILE_DEFINITIONS "NET_WEBRTC;RTC_STATIC"
                              INCLUDE_DIRECTORIES "${NL_NETDEPS}/include")
  set(NL_NET_LIBS ${NL_NETDEPS}/lib/libdatachannel.a ${NL_NETDEPS}/lib/libjuice.a ${NL_NETDEPS}/lib/libusrsctp.a
                  ${NL_NETDEPS}/lib/libmbedtls.a ${NL_NETDEPS}/lib/libmbedx509.a ${NL_NETDEPS}/lib/libmbedcrypto.a)
  if(WIN32)
    list(APPEND NL_NET_LIBS ws2_32 iphlpapi bcrypt crypt32)
  endif()
  target_link_libraries(3dnewland PRIVATE ${NL_NET_LIBS})
  message(STATUS "online co-op: yes (${NL_NETDEPS})")
else()
  message(STATUS "online co-op: no (no NL_NETDEPS: tools/build_netdeps.sh)")
  if(WIN32)
    target_link_libraries(3dnewland PRIVATE ws2_32)
  endif()
endif()
