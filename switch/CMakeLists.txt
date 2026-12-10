# Horizon NRO build. Invoked from the repo-root CMakeLists via add_subdirectory(switch).
# Two executables share this file:
#   jetforcegemini_hello — Docker/libnx/SDL/GL probe (no recompiler, no corpus, no GLideN64, no imgui/glad)
#   jetforcegemini-nx    — game NRO + static GLideN64 (Mesa/EGL, GL 3.3) + Dear ImGui / switch-glad
#
# CODEGEN_POLICY=host-only: RecompiledFuncs/ and rsp/aspMain.cpp are bind-mounted from
# JFG_PC_RECOMP (see scripts/switch-sh). Compile GLideN64 sources here (do not
# add_subdirectory lib/GLideN64). Do not add_subdirectory lib/rt64 or lib/RmlUi,
# or compile RecompiledPatches — this game wraps via jfg_wrapped.c.

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  cmake_minimum_required(VERSION 3.24)
  project(JetForceGeminiNX VERSION 0.1.0 LANGUAGES C CXX)
  if(NOT NINTENDO_SWITCH)
    message(FATAL_ERROR
      "switch/ is a Horizon NRO (CMAKE_SYSTEM_NAME=${CMAKE_SYSTEM_NAME}). Configure with:\n"
      "  -DCMAKE_TOOLCHAIN_FILE=\$DEVKITPRO/cmake/Switch.cmake\n"
      "via ./scripts/build-nro.sh")
  endif()
  option(JFGNX_BUILD_GAME "Build jetforcegemini-nx (disable for the hello probe)" ON)
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.24.0")
  cmake_policy(SET CMP0135 NEW)
endif()

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(SWITCH_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(N64MR "${REPO_ROOT}/lib/N64ModernRuntime")

set(JFGNX_RECOMPILED_FUNCS_DIR "${REPO_ROOT}/RecompiledFuncs" CACHE PATH
  "Bind-mounted PC RecompiledFuncs (CODEGEN_POLICY=host-only)")

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)
pkg_check_modules(GLESV2 REQUIRED glesv2)
pkg_check_modules(EGL REQUIRED egl)

function(jfgnx_gl_dirs target)
  target_include_directories(${target} PRIVATE
    ${SDL2_INCLUDE_DIRS}
    ${GLESV2_INCLUDE_DIRS}
    ${EGL_INCLUDE_DIRS}
  )
  target_link_directories(${target} PRIVATE
    ${SDL2_LIBRARY_DIRS}
    ${GLESV2_LIBRARY_DIRS}
    ${EGL_LIBRARY_DIRS}
  )
endfunction()

function(jfgnx_gl_libs target)
  # SDL2.pc does not pull GLESv2; mesa needs glapi/drm_nouveau/stdc++ as well.
  target_link_libraries(${target} PRIVATE
    SDL2
    GLESv2
    EGL
    glapi
    drm_nouveau
    nx
    pthread
    stdc++
    m
  )
endfunction()

function(jfgnx_nro target nacp_name author)
  nx_generate_nacp(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${target}.nacp"
    NAME "${nacp_name}"
    AUTHOR "${author}"
    VERSION "${PROJECT_VERSION}"
  )
  nx_create_nro(${target}
    NACP "${CMAKE_CURRENT_BINARY_DIR}/${target}.nacp"
  )
endfunction()

function(jfgnx_pick_source out_var)
  foreach(cand IN LISTS ARGN)
    if(EXISTS "${cand}")
      set(${out_var} "${cand}" PARENT_SCOPE)
      return()
    endif()
  endforeach()
  set(${out_var} "" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------------------
# jetforcegemini_hello — Docker / libnx / SDL/GL probe (no N64MR, no corpus).
# vsync.cpp / perf.cpp are game-NRO only (JFGNX_GAME_SOURCES below).
# ---------------------------------------------------------------------------
if(NOT EXISTS "${SWITCH_DIR}/hello.c")
  message(FATAL_ERROR
    "switch/hello.c is missing. The hello NRO is a GLES2 probe (no N64ModernRuntime).")
endif()

add_executable(jetforcegemini_hello hello.c)
target_include_directories(jetforcegemini_hello PRIVATE "${SWITCH_DIR}/platform")
target_compile_definitions(jetforcegemini_hello PRIVATE
  ENABLE_NXLINK=1
  SDL_MAIN_HANDLED
  JFGNX_HELLO_VERSION="${PROJECT_VERSION}"
)
target_compile_options(jetforcegemini_hello PRIVATE
  -Wall
  -Wextra
  -Werror=implicit-function-declaration
  -Werror=return-type
  ${SDL2_CFLAGS_OTHER}
)
jfgnx_gl_dirs(jetforcegemini_hello)
jfgnx_gl_libs(jetforcegemini_hello)
jfgnx_nro(jetforcegemini_hello "Jet Force Gemini Hello" "JetForceGemini-NX")

# ---------------------------------------------------------------------------
# jetforcegemini-nx — recompiled game + static GLideN64 plugin
# ---------------------------------------------------------------------------
if(NOT JFGNX_BUILD_GAME)
  message(STATUS "JFGNX_BUILD_GAME=OFF — skipping jetforcegemini-nx")
  return()
endif()

if(NOT EXISTS "${N64MR}/CMakeLists.txt")
  message(FATAL_ERROR
    "lib/N64ModernRuntime is missing. git submodule update --init --recursive lib/N64ModernRuntime")
endif()

# Corpus is bind-mounted from JFG_PC_RECOMP; never committed. Hello skips this.
set(FUNCS_DIR "${JFGNX_RECOMPILED_FUNCS_DIR}")
set(ASPMAIN "${REPO_ROOT}/rsp/aspMain.cpp")
file(GLOB FUNC_C_SOURCES CONFIGURE_DEPENDS "${FUNCS_DIR}/*.c")
file(GLOB FUNC_CXX_SOURCES CONFIGURE_DEPENDS "${FUNCS_DIR}/*.cpp")

set(FUNCS_MISSING)
if(NOT FUNC_C_SOURCES)
  list(APPEND FUNCS_MISSING "${FUNCS_DIR}/*.c")
endif()
set(_has_jfg_wrapped FALSE)
foreach(_src IN LISTS FUNC_C_SOURCES)
  if(_src MATCHES "jfg_wrapped\\.c$")
    set(_has_jfg_wrapped TRUE)
  endif()
endforeach()
if(NOT _has_jfg_wrapped)
  list(APPEND FUNCS_MISSING "${FUNCS_DIR}/jfg_wrapped.c")
endif()
if(NOT EXISTS "${FUNCS_DIR}/recomp_overlays.inl")
  list(APPEND FUNCS_MISSING "${FUNCS_DIR}/recomp_overlays.inl")
endif()

set(ASPMAIN_OK FALSE)
if(EXISTS "${ASPMAIN}")
  file(READ "${ASPMAIN}" _asp_head LIMIT 512)
  if(_asp_head MATCHES "aspMain")
    set(ASPMAIN_OK TRUE)
  endif()
endif()
if(NOT ASPMAIN_OK)
  list(APPEND FUNCS_MISSING "${ASPMAIN}")
endif()

if(FUNCS_MISSING)
  string(REPLACE ";" "\n  " _funcs_fmt "${FUNCS_MISSING}")
  message(FATAL_ERROR
    "CODEGEN_POLICY=host-only: the PC corpus is not mounted (or is empty).\n"
    "  Missing:\n  ${_funcs_fmt}\n"
    "Bind-mount JFG_PC_RECOMP (RecompiledFuncs/ + rsp/aspMain.cpp) via ./scripts/build-nro.sh.\n"
    "Do not copy the ROM into Docker. There is no RecompiledPatches/ for this game.")
endif()

# Host allowlist (host/jfg): TUs with JFG_WRAP plus glue/prelink/game/diagnostics/options
# and the supporting TUs they call (camera, cutscene skip, locale files, ...).
# Denylist is a safety net if the whole PC src/jfg tree is copied by mistake.
file(GLOB HOST_JFG_SOURCES CONFIGURE_DEPENDS "${REPO_ROOT}/host/jfg/*.cpp")
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_lua\\.cpp$")
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_ui_[^/]+\\.cpp$")
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_update_check\\.cpp$")
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_launch\\.cpp$")
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_music\\.cpp$")
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_pack_install\\.cpp$")
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_settings_api\\.cpp$")
# ImGui / RmlUi / GitHub store TUs: stubs live in switch/shim/jfg_host_stubs.cpp.
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_tick\\.cpp$")
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_profiles\\.cpp$")
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_overlay\\.cpp$")
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_overlay_font\\.cpp$")
list(FILTER HOST_JFG_SOURCES EXCLUDE REGEX "/jfg_mod_store\\.cpp$")

set(HOST_JFG_REQUIRED
  "${REPO_ROOT}/host/jfg/jfg_glue.cpp"
  "${REPO_ROOT}/host/jfg/jfg_prelink.cpp"
  "${REPO_ROOT}/host/jfg/jfg_game.cpp"
  "${REPO_ROOT}/host/jfg/jfg_diagnostics.cpp"
  "${REPO_ROOT}/host/jfg/jfg_options.cpp"
)

jfgnx_pick_source(JFGNX_MMAN
  "${SWITCH_DIR}/platform/mman.c"
  "${SWITCH_DIR}/platform/mman.cpp"
  "${SWITCH_DIR}/shim/mman.c"
)
jfgnx_pick_source(JFGNX_THREADS
  "${SWITCH_DIR}/platform/threads.cpp"
  "${SWITCH_DIR}/platform/threads.c"
)
jfgnx_pick_source(JFGNX_INPUT
  "${SWITCH_DIR}/platform/input.cpp"
  "${SWITCH_DIR}/platform/input.c"
)
jfgnx_pick_source(JFGNX_AUDIO
  "${SWITCH_DIR}/platform/audio.cpp"
  "${SWITCH_DIR}/platform/audio.c"
)
jfgnx_pick_source(JFGNX_FS
  "${SWITCH_DIR}/platform/fs.cpp"
  "${SWITCH_DIR}/platform/fs.c"
)
jfgnx_pick_source(JFGNX_WINDOW
  "${SWITCH_DIR}/platform/window_switch.c"
  "${SWITCH_DIR}/platform/window.cpp"
  "${SWITCH_DIR}/platform/window.c"
)
# core_switch is VidExt 3.3 core + in-memory Config + strong dlsym.
# Renderer: GLideN64Context (PluginStartup / interpolated ProcessDList / UpdateScreen).
jfgnx_pick_source(JFGNX_CORE_SWITCH
  "${SWITCH_DIR}/core_switch.cpp"
)
jfgnx_pick_source(JFGNX_RENDERER
  "${SWITCH_DIR}/renderer/gliden64_context.cpp"
)

set(JFGNX_GAME_SOURCES
  "${SWITCH_DIR}/main.cpp"
  ${JFGNX_CORE_SWITCH}
  ${JFGNX_RENDERER}
  "${SWITCH_DIR}/platform/nx_log.cpp"
  "${SWITCH_DIR}/platform/nx_init.cpp"
  ${JFGNX_MMAN}
  ${JFGNX_THREADS}
  ${JFGNX_INPUT}
  ${JFGNX_AUDIO}
  ${JFGNX_FS}
  ${JFGNX_WINDOW}
  # Phase 8: VI display vsync + APM Docked GPU. Hello does not compile these.
  "${SWITCH_DIR}/platform/vsync.cpp"
  "${SWITCH_DIR}/platform/perf.cpp"
  # NX Options shell (ImGui overlay). Hello does not compile these.
  "${SWITCH_DIR}/frontend/nx_settings.cpp"
  "${SWITCH_DIR}/frontend/nx_bindings.cpp"
  "${SWITCH_DIR}/frontend/nx_menu.cpp"
  "${SWITCH_DIR}/frontend/nx_menu_widgets.cpp"
  "${REPO_ROOT}/host/runtime/overlays.cpp"
  "${REPO_ROOT}/host/runtime/rsp.cpp"
  "${REPO_ROOT}/host/runtime/threads.cpp"
  "${ASPMAIN}"
  ${HOST_JFG_SOURCES}
)

# jfg_texture_packs.cpp (zip .rtz) and jfg_deflate.cpp (raw deflate for asset mods).
# Compile miniz.c as its own TU so MINIZ_NO_DEFLATE_APIS from librecomp/mods.hpp
# does not hide mz_deflate* the way a combined include would.
if(EXISTS "${N64MR}/thirdparty/miniz/miniz.c")
  list(APPEND JFGNX_GAME_SOURCES "${N64MR}/thirdparty/miniz/miniz.c")
endif()

set(JFGNX_GAME_MISSING)
foreach(src ${JFGNX_GAME_SOURCES} ${HOST_JFG_REQUIRED})
  if(src AND NOT EXISTS "${src}")
    list(APPEND JFGNX_GAME_MISSING "${src}")
  endif()
endforeach()
if(NOT HOST_JFG_SOURCES)
  list(APPEND JFGNX_GAME_MISSING "${REPO_ROOT}/host/jfg/*.cpp")
endif()
if(NOT EXISTS "${REPO_ROOT}/include/jfg_dynamic.h")
  list(APPEND JFGNX_GAME_MISSING "${REPO_ROOT}/include/jfg_dynamic.h")
endif()
if(NOT JFGNX_MMAN)
  list(APPEND JFGNX_GAME_MISSING "${SWITCH_DIR}/platform/mman.c")
endif()
if(NOT JFGNX_THREADS)
  list(APPEND JFGNX_GAME_MISSING "${SWITCH_DIR}/platform/threads.cpp")
endif()
if(NOT JFGNX_INPUT)
  list(APPEND JFGNX_GAME_MISSING "${SWITCH_DIR}/platform/input.cpp")
endif()
if(NOT JFGNX_AUDIO)
  list(APPEND JFGNX_GAME_MISSING "${SWITCH_DIR}/platform/audio.cpp")
endif()
if(NOT JFGNX_WINDOW)
  list(APPEND JFGNX_GAME_MISSING "${SWITCH_DIR}/platform/window_switch.c")
endif()
if(NOT EXISTS "${SWITCH_DIR}/platform/vsync.cpp")
  list(APPEND JFGNX_GAME_MISSING "${SWITCH_DIR}/platform/vsync.cpp")
endif()
if(NOT EXISTS "${SWITCH_DIR}/platform/perf.cpp")
  list(APPEND JFGNX_GAME_MISSING "${SWITCH_DIR}/platform/perf.cpp")
endif()
if(NOT EXISTS "${SWITCH_DIR}/frontend/nx_menu.cpp")
  list(APPEND JFGNX_GAME_MISSING "${SWITCH_DIR}/frontend/nx_menu.cpp")
endif()
if(NOT JFGNX_CORE_SWITCH)
  list(APPEND JFGNX_GAME_MISSING "${SWITCH_DIR}/core_switch.cpp")
endif()
if(NOT JFGNX_RENDERER)
  list(APPEND JFGNX_GAME_MISSING "${SWITCH_DIR}/renderer/gliden64_context.cpp")
endif()
if(JFGNX_GAME_MISSING)
  list(REMOVE_DUPLICATES JFGNX_GAME_MISSING)
  string(REPLACE ";" "\n  " _missing_fmt "${JFGNX_GAME_MISSING}")
  message(FATAL_ERROR
    "jetforcegemini-nx is missing sources:\n  ${_missing_fmt}\n"
    "Finish the switch/ platform, GLideN64Context, shims, and host/jfg allowlist, then reconfigure.")
endif()

set(BUILD_SHARED_LIBS OFF)
set(FMT_INSTALL OFF CACHE BOOL "" FORCE)
set(FMT_TEST OFF CACHE BOOL "" FORCE)
set(FMT_DOC OFF CACHE BOOL "" FORCE)
set(FMT_OS OFF CACHE BOOL "" FORCE)

# Shim headers (sys/mman.h, dlfcn.h, WindowHandle, recomp_ui) win over vendored ones.
include_directories(BEFORE "${SWITCH_DIR}/shim")
# newlib hides POSIX under strict -std=c++20; concurrentqueue wants POSIX semaphores.
add_compile_definitions(
  _GNU_SOURCE=1
  FMT_USE_FALLBACK_FILE=1
  __unix__
  # Mesa eglplatform.h prefers X11 when __unix__ is set; Switch has no X11.
  EGL_NO_X11
  SDL_MAIN_HANDLED
)

add_subdirectory("${N64MR}" "${CMAKE_BINARY_DIR}/N64ModernRuntime")

if(TARGET ultramodern)
  target_include_directories(ultramodern BEFORE PUBLIC "${SWITCH_DIR}/shim")
endif()
if(TARGET librecomp)
  target_include_directories(librecomp BEFORE PUBLIC
    "${SWITCH_DIR}/shim"
    "${SWITCH_DIR}/shim/librecomp"
  )
endif()
if(TARGET LiveRecomp)
  target_include_directories(LiveRecomp PRIVATE "${SWITCH_DIR}/shim")
endif()

# librecomp links N64Recomp + LiveRecomp (sljit ARM64). Exclude host CLIs only.
foreach(host_tgt N64RecompCLI RSPRecomp RecompModTool OfflineModRecomp LiveRecompTest RecompModMerger)
  if(TARGET ${host_tgt})
    set_target_properties(${host_tgt} PROPERTIES EXCLUDE_FROM_ALL TRUE)
  endif()
endforeach()

set(RECOMP_INCLUDES
  "${REPO_ROOT}/include"
  "${REPO_ROOT}/host/jfg"
  "${REPO_ROOT}/host/runtime"
  "${N64MR}/ultramodern/include"
  "${N64MR}/librecomp/include"
  "${N64MR}/N64Recomp/include"
  "${FUNCS_DIR}"
)
set(RECOMP_C_FLAGS
  -fno-strict-aliasing
  -falign-functions=16
  -Wno-unused-variable
  -Wno-unused-function
  $<$<COMPILE_LANGUAGE:C>:-Wno-implicit-function-declaration>
  $<$<COMPILE_LANGUAGE:C>:-Wno-int-conversion>
  $<$<COMPILE_LANGUAGE:C>:-Wno-incompatible-pointer-types>
)

add_library(RecompiledFuncs STATIC ${FUNC_C_SOURCES} ${FUNC_CXX_SOURCES})
target_include_directories(RecompiledFuncs PRIVATE
  ${RECOMP_INCLUDES}
  "${SWITCH_DIR}/shim"
)
# Toolchain Release is -g -O2; this -O3 is last so GCC uses it.
target_compile_options(RecompiledFuncs PRIVATE
  ${RECOMP_C_FLAGS}
  $<$<CONFIG:Release>:-O3>
)
# No RECOMP_FUNC_WEAK: this game has no PatchesLib. Wrappers live in jfg_wrapped.c.

# GLideN64 as a static mupen64plus plugin: desktop GL through Mesa/EGL (same
# pattern as Goemon). NOHQ = TxFilterStub, NO_OSD = TextDrawerStub.
# Do not define GLES — shaders are desktop OpenGL; GLESv2 is the portlib name.
if(NOT EXISTS "${REPO_ROOT}/lib/GLideN64/src")
  message(FATAL_ERROR
    "lib/GLideN64 is missing. git submodule update --init lib/GLideN64")
endif()
if(NOT EXISTS "${SWITCH_DIR}/gliden64/Revision.h")
  message(FATAL_ERROR "switch/gliden64/Revision.h is missing")
endif()

set(GLIDEN64_DIR "${REPO_ROOT}/lib/GLideN64/src")
include("${SWITCH_DIR}/gliden64_sources.cmake")
# ARM64 substitutions used by Android/Goemon: CRC32 hardware + NEON matrices.
list(REMOVE_ITEM GLIDEN64_SOURCES
  "${GLIDEN64_DIR}/CRC32.cpp"
  "${GLIDEN64_DIR}/3DMath.cpp"
  "${GLIDEN64_DIR}/RSP_LoadMatrix.cpp"
)
list(APPEND GLIDEN64_SOURCES
  "${GLIDEN64_DIR}/CRC32_ARMV8.cpp"
  "${GLIDEN64_DIR}/Neon/3DMathNeon.cpp"
  "${GLIDEN64_DIR}/Neon/gSPNeon.cpp"
  "${GLIDEN64_DIR}/Neon/RSP_LoadMatrixNeon.cpp"
)

if(NOT EXISTS "${SWITCH_DIR}/gliden64_jfg.cpp")
  message(FATAL_ERROR "switch/gliden64_jfg.cpp is missing")
endif()
if(NOT EXISTS "${SWITCH_DIR}/gliden64_rt64ex.cpp")
  message(FATAL_ERROR "switch/gliden64_rt64ex.cpp is missing")
endif()
set(GLIDEN64_JFG_SRC "${SWITCH_DIR}/gliden64_jfg.cpp")

add_library(GLideN64 STATIC
  ${GLIDEN64_SOURCES}
  ${GLIDEN64_JFG_SRC}
  "${SWITCH_DIR}/gliden64_rt64ex.cpp"
)
target_include_directories(GLideN64 PRIVATE
  "${SWITCH_DIR}/shim"
  "${SWITCH_DIR}/platform"
  "${SWITCH_DIR}/frontend"
  "${GLIDEN64_DIR}"
  "${GLIDEN64_DIR}/inc"
  "${GLIDEN64_DIR}/osal"
  "${SWITCH_DIR}/gliden64"
  ${EGL_INCLUDE_DIRS}
  ${GLESV2_INCLUDE_DIRS}
)
target_compile_definitions(GLideN64 PRIVATE
  MUPENPLUSAPI
  TXFILTER_LIB
  OS_LINUX
  EGL
  EGL_NO_X11
  NDEBUG
  __NEON_OPT
  __VEC4_OPT
)
# winlnxdefs.h #defines true/false, which breaks C++20 <format>.
set_target_properties(GLideN64 PROPERTIES
  CXX_STANDARD 17
  CXX_STANDARD_REQUIRED YES
  CXX_EXTENSIONS ON
)
# -ffast-math only on the plugin (NEON/3DMath). RecompiledFuncs is MIPS
# recomp (IEEE/overflow); do not put this on the NRO or link line (LTO
# would then apply it to the whole program).
target_compile_options(GLideN64 PRIVATE
  -Wno-narrowing
  $<$<COMPILE_LANGUAGE:CXX>:-fpermissive>
  $<$<CONFIG:Release>:-O3>
  $<$<CONFIG:Release>:-ffast-math>
)
# Tegra X1 (Cortex-A57) has the optional ARMv8 CRC32 extension; the
# CRC32_ARMV8.cpp path needs it even if the rest of the plugin does not.
set_source_files_properties("${GLIDEN64_DIR}/CRC32_ARMV8.cpp"
  PROPERTIES COMPILE_OPTIONS "-march=armv8-a+crc")

# Dear ImGui OpenGL3 backend through switch-glad (desktop GL loader).
# Runtime Init uses "#version 330 core" (same as VidExt CORE 3.3).
# No imgui_impl_sdl2 — the NX menu polls the pad (nx_menu.cpp).
# Game NRO only; jetforcegemini_hello does not link this.
set(IMGUI_DIR "${REPO_ROOT}/lib/imgui")
if(NOT EXISTS "${IMGUI_DIR}/imgui.cpp")
  message(FATAL_ERROR
    "lib/imgui is missing. git submodule update --init lib/imgui")
endif()

# Portlib .pc is libglad; the archive is still -lglad. Do not pass
# GLAD_INCLUDE_DIRS into ninja — libglad.pc uses prefix=$(DEVKITPRO)/...
pkg_check_modules(GLAD REQUIRED libglad)
find_path(GLAD_INCLUDE_DIR NAMES glad/glad.h REQUIRED
  HINTS "$ENV{DEVKITPRO}/portlibs/switch/include"
)
find_library(GLAD_LIBRARY NAMES glad REQUIRED
  HINTS "$ENV{DEVKITPRO}/portlibs/switch/lib"
)

add_library(imgui STATIC
  "${IMGUI_DIR}/imgui.cpp"
  "${IMGUI_DIR}/imgui_draw.cpp"
  "${IMGUI_DIR}/imgui_tables.cpp"
  "${IMGUI_DIR}/imgui_widgets.cpp"
  "${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp"
)
target_include_directories(imgui PUBLIC
  "${IMGUI_DIR}"
  "${IMGUI_DIR}/backends"
  "${GLAD_INCLUDE_DIR}"
)
# Horizon has no waitpid/execvp; the default OpenInShell handler forks xdg-open.
target_compile_definitions(imgui PRIVATE
  IMGUI_IMPL_OPENGL_LOADER_CUSTOM
  IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS
)
set_source_files_properties("${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp"
  PROPERTIES COMPILE_OPTIONS "-include;glad/glad.h")
target_link_libraries(imgui PUBLIC ${GLAD_LIBRARY})

file(GLOB JFGNX_SHIM_SOURCES CONFIGURE_DEPENDS
  "${SWITCH_DIR}/shim/*.c"
  "${SWITCH_DIR}/shim/*.cpp"
)
# pick_source may already have taken shim/mman.c (or threads/input) from platform/.
if(JFGNX_MMAN)
  list(REMOVE_ITEM JFGNX_SHIM_SOURCES "${JFGNX_MMAN}")
endif()

add_executable(jetforcegemini-nx
  ${JFGNX_GAME_SOURCES}
  ${JFGNX_SHIM_SOURCES}
)

target_include_directories(jetforcegemini-nx PRIVATE
  "${SWITCH_DIR}/shim"
  "${SWITCH_DIR}/platform"
  "${SWITCH_DIR}/renderer"
  "${SWITCH_DIR}/frontend"
  "${SWITCH_DIR}"
  "${IMGUI_DIR}"
  "${IMGUI_DIR}/backends"
  "${GLAD_INCLUDE_DIR}"
  "${REPO_ROOT}/lib/GLideN64/src/inc"
  ${RECOMP_INCLUDES}
  "${REPO_ROOT}"
  "${N64MR}/thirdparty"
  "${N64MR}/thirdparty/miniz"
  "${N64MR}/thirdparty/concurrentqueue"
  "${N64MR}/thirdparty/sse2neon"
)
jfgnx_gl_dirs(jetforcegemini-nx)

target_compile_definitions(jetforcegemini-nx PRIVATE
  ENABLE_NXLINK=1
  JFGNX_SWITCH_VERSION="${PROJECT_VERSION}"
)

target_compile_options(jetforcegemini-nx PRIVATE
  -fno-strict-aliasing
  -fms-extensions
  -Wall
  -Wextra
  -Wno-unused-parameter
  -Wno-missing-field-initializers
  ${SDL2_CFLAGS_OTHER}
  $<$<CONFIG:Release>:-O3>
)

# libnx default stacks are 128 KiB; recomp threads need ~1 MiB (see platform/threads).
target_link_options(jetforcegemini-nx PRIVATE
  -Wl,--wrap=pthread_create,--wrap=pthread_detach
)

# NintendoSwitch does not predefine LINK_GROUP:RESCAN; RecompiledFuncs ↔ librecomp cycle.
set(CMAKE_C_LINK_GROUP_USING_RESCAN "LINKER:--start-group" "LINKER:--end-group")
set(CMAKE_C_LINK_GROUP_USING_RESCAN_SUPPORTED TRUE)
set(CMAKE_CXX_LINK_GROUP_USING_RESCAN "LINKER:--start-group" "LINKER:--end-group")
set(CMAKE_CXX_LINK_GROUP_USING_RESCAN_SUPPORTED TRUE)

target_link_libraries(jetforcegemini-nx PRIVATE
  "$<LINK_GROUP:RESCAN,RecompiledFuncs,librecomp,ultramodern>"
  GLideN64
  imgui
  ${GLAD_LIBRARY}
)
jfgnx_gl_libs(jetforcegemini-nx)

jfgnx_nro(jetforcegemini-nx "Jet Force Gemini NX" "JetForceGemini-NX")

# LTO/IPO, Release only. GLideN64 upstream USE_IPO does not run on this static
# add_library. Do not IPO imgui / N64MR / hello. -ffast-math is only on GLideN64.
include(CheckIPOSupported)
check_ipo_supported(RESULT JFGNX_IPO_SUPPORTED OUTPUT JFGNX_IPO_OUTPUT LANGUAGES C CXX)
if(JFGNX_IPO_SUPPORTED)
  message(STATUS
    "JetForceGeminiNX: IPO/LTO supported — enabling Release on "
    "GLideN64, RecompiledFuncs, jetforcegemini-nx")
  foreach(_jfgnx_ipo_tgt IN ITEMS RecompiledFuncs GLideN64 jetforcegemini-nx)
    set_property(TARGET ${_jfgnx_ipo_tgt} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    if(CMAKE_BUILD_TYPE STREQUAL "Release")
      set_property(TARGET ${_jfgnx_ipo_tgt} PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    endif()
  endforeach()
  unset(_jfgnx_ipo_tgt)
  # GCC LTO codegen uses the link-line -O (toolchain Release is -O2).
  target_link_options(jetforcegemini-nx PRIVATE $<$<CONFIG:Release>:-O3>)
else()
  message(WARNING "JetForceGeminiNX: IPO/LTO not supported:\n${JFGNX_IPO_OUTPUT}")
endif()

message(STATUS
  "JetForceGeminiNX ${PROJECT_VERSION} — jetforcegemini_hello + jetforcegemini-nx "
  "(static GLideN64, imgui/glad, no PatchesLib/RT64/RmlUi; corpus ${FUNCS_DIR})")
