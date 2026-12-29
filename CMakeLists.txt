cmake_minimum_required(VERSION 3.21)
project(BlueFountainEngine C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(MSVC)
    add_compile_options(/W3)
else()
    add_compile_options(-Wall -Wextra -pedantic)
endif()
if(WIN32)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE
                            NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

option(BFE_WITH_SDL "Build with SDL3 rendering/input/audio support" ON)
option(BFE_BUILD_BLUESTONE "Build the native Blue Stone Forge CLI compiler (Linux x86-64)" OFF)
set(BFE_STAGE0_REDSTONE "" CACHE FILEPATH
    "REAL Red Stone Forge stage-0 compiler used to bootstrap Blue Stone Forge")
set(BFE_PLATFORM_HOST_VERSION "0.1.0" CACHE STRING "Grey-box platform host artifact version")
set(BFE_PLATFORM_HOST_ABI 1)
set(BFE_PLATFORM_HOST_CAPABILITIES 63)

if(BFE_WITH_SDL)
    include(FetchContent)
    find_package(SDL3 3.2 QUIET CONFIG)
    if(NOT SDL3_FOUND AND NOT TARGET SDL3::SDL3)
        message(STATUS "SDL3 not found; fetching pinned SDL3 release")
        if(ANDROID)
            set(SDL_SHARED ON CACHE BOOL "" FORCE)
            set(SDL_STATIC OFF CACHE BOOL "" FORCE)
            set(SDL_ANDROID_JAR ON CACHE BOOL "" FORCE)
        else()
            set(SDL_SHARED OFF CACHE BOOL "" FORCE)
            set(SDL_STATIC ON CACHE BOOL "" FORCE)
        endif()
        set(SDL_TESTS OFF CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(SDL3
            GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
            GIT_TAG release-3.2.20
            GIT_SHALLOW TRUE
            GIT_PROGRESS TRUE)
        FetchContent_MakeAvailable(SDL3)
    endif()
    find_package(SDL3_ttf 3.2 QUIET CONFIG)
    if(NOT SDL3_ttf_FOUND AND NOT TARGET SDL3_ttf::SDL3_ttf)
        message(STATUS "SDL3_ttf not found; fetching pinned SDL3_ttf release")
        set(SDLTTF_VENDORED ON CACHE BOOL "" FORCE)
        set(SDLTTF_HARFBUZZ OFF CACHE BOOL "" FORCE)
        set(SDLTTF_PLUTOSVG OFF CACHE BOOL "" FORCE)
        set(SDLTTF_SAMPLES OFF CACHE BOOL "" FORCE)
        set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(SDL3_ttf
            GIT_REPOSITORY https://github.com/libsdl-org/SDL_ttf.git
            GIT_TAG release-3.2.2
            GIT_SHALLOW TRUE
            GIT_PROGRESS TRUE)
        FetchContent_MakeAvailable(SDL3_ttf)
    endif()
endif()

# Anima (C host/platform layer)
file(GLOB ANIMA_SOURCES CONFIGURE_DEPENDS "anima/src/*.c")
list(FILTER ANIMA_SOURCES EXCLUDE REGEX "main\\.c$")
add_library(anima STATIC ${ANIMA_SOURCES}
    third_party/monocypher/monocypher.c)
target_include_directories(anima PUBLIC anima/include PRIVATE third_party/monocypher)
if(NOT MSVC)
    target_link_libraries(anima PUBLIC m)
endif()
if(WIN32)
    target_link_libraries(anima PUBLIC bcrypt)
endif()
if(BFE_WITH_SDL AND TARGET SDL3::SDL3)
    target_compile_definitions(anima PUBLIC BFE_HAVE_SDL3)
    target_link_libraries(anima PUBLIC SDL3::SDL3)
    if(TARGET SDL3_ttf::SDL3_ttf)
        target_compile_definitions(anima PUBLIC BFE_HAVE_TTF)
        target_link_libraries(anima PUBLIC SDL3_ttf::SDL3_ttf)
    endif()
endif()

# Game executable. BEAL content and worlds are executed by the embedded
# Blue Stone Forge native runtime image. On Android the same entry point is
# built as libmain.so for SDLActivity.
if(ANDROID)
    add_library(game SHARED anima/src/main.c android/src/android_bootstrap.c)
    set_target_properties(game PROPERTIES OUTPUT_NAME "main")
    target_link_options(game PRIVATE "-Wl,-z,max-page-size=16384"
                                      "-Wl,-z,common-page-size=16384")
else()
    add_executable(game anima/src/main.c)
endif()
target_link_libraries(game PRIVATE anima)
target_include_directories(game PRIVATE anima/include)
if(MSVC)
    target_link_libraries(game PRIVATE ${CMAKE_DL_LIBS})
    if(WIN32)
        # The embedded BEAL runtime evaluator uses deep recursion; reserve the
        # same 256 MiB stack that the Linux host raises with setrlimit.
        target_link_options(game PRIVATE "/STACK:268435456,1048576")
    endif()
else()
    target_link_libraries(game PRIVATE m ${CMAKE_DL_LIBS})
    if(MINGW)
        target_link_options(game PRIVATE "-Wl,--stack,268435456")
    endif()
endif()

enable_testing()

add_executable(test_anima test/test_anima.c)
target_link_libraries(test_anima PRIVATE anima)
add_test(NAME AnimaTests COMMAND test_anima)
set_tests_properties(AnimaTests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

if(UNIX)
    add_test(NAME HeadlessTests COMMAND sh "${CMAKE_SOURCE_DIR}/test/test_headless.sh" $<TARGET_FILE:game>)
    set_tests_properties(HeadlessTests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

    add_test(NAME ArcCliTest COMMAND sh "${CMAKE_SOURCE_DIR}/test/arc_cli_test.sh" $<TARGET_FILE:game>)
    set_tests_properties(ArcCliTest PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 120)

    add_test(NAME ProjectExportTest COMMAND sh "${CMAKE_SOURCE_DIR}/test/export_test.sh" $<TARGET_FILE:game>)
    set_tests_properties(ProjectExportTest PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 240)
endif()

if(TARGET SDL3::SDL3 AND UNIX)
    add_test(NAME PerformanceLogTest COMMAND sh "${CMAKE_SOURCE_DIR}/test/performance_log_test.sh" $<TARGET_FILE:game>)
    set_tests_properties(PerformanceLogTest PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

    add_test(NAME Renderer3DVisibilityProbe COMMAND sh "${CMAKE_SOURCE_DIR}/test/renderer3d_visibility_probe.sh" $<TARGET_FILE:game>)
    set_tests_properties(Renderer3DVisibilityProbe PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        TIMEOUT 30
        SKIP_RETURN_CODE 77)
endif()

add_test(NAME ProjectManifestTest COMMAND game --headless --ticks 1 --project test/fixtures/project-world)
set_tests_properties(ProjectManifestTest PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30)

add_test(NAME VesselTest COMMAND game --headless --ticks 1 --project test/fixtures/vessel-world test/beal_vessel.beal)
set_tests_properties(VesselTest PROPERTIES
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30
    ENVIRONMENT "BFE_SAVE_DIR=${CMAKE_BINARY_DIR}/test-saves")


# Blue Stone Forge grey-box headless platform host (Linux x86-64).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64")
    add_executable(platform_host anima/src/platform_host_main.c anima/src/file_util.c)
    target_include_directories(platform_host PRIVATE anima/include)
    set_target_properties(platform_host PROPERTIES
        OUTPUT_NAME "platform-host"
        POSITION_INDEPENDENT_CODE ON
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    target_compile_definitions(platform_host PRIVATE
        "BFE_PLATFORM_HOST_VERSION=\"${BFE_PLATFORM_HOST_VERSION}\""
        "BFE_PLATFORM_HOST_TARGET=\"x86_64-linux-sysv\""
        "BFE_PLATFORM_HOST_BACKEND=\"HEADLESS\""
        "BFE_PLATFORM_HOST_ABI=${BFE_PLATFORM_HOST_ABI}"
        "BFE_PLATFORM_HOST_CAPABILITIES=${BFE_PLATFORM_HOST_CAPABILITIES}")
    add_custom_command(TARGET platform_host POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            "-DHOST_FILE=$<TARGET_FILE:platform_host>"
            "-DHOST_FILE_REL=bin/platform-host"
            "-DMETA_FILE=${CMAKE_BINARY_DIR}/platform-host.meta.beal"
            "-DHOST_VERSION=${BFE_PLATFORM_HOST_VERSION}"
            "-DTARGET_TRIPLE=x86_64-linux-sysv"
            "-DBACKEND=HEADLESS"
            "-DHOST_ABI=${BFE_PLATFORM_HOST_ABI}"
            "-DCAPABILITIES=${BFE_PLATFORM_HOST_CAPABILITIES}"
            -P "${CMAKE_SOURCE_DIR}/cmake/WritePlatformHostMeta.cmake"
        COMMENT "Writing platform-host metadata manifest"
        VERBATIM)
    add_test(NAME PlatformHostArtifactTest
        COMMAND sh "${CMAKE_SOURCE_DIR}/test/platform_host_test.sh"
                "$<TARGET_FILE:platform_host>"
                "${CMAKE_BINARY_DIR}/platform-host.meta.beal"
                "${BFE_PLATFORM_HOST_VERSION}"
                "x86_64-linux-sysv"
                "HEADLESS")
    set_tests_properties(PlatformHostArtifactTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30)
endif()

# Blue Stone Forge: native BEAL compiler bsfrg command-line driver.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64")
    set(BLUESTONE_BIN "${CMAKE_BINARY_DIR}/bin/bluestone")
    set(BLUESTONE_ASM "${CMAKE_BINARY_DIR}/bin/bluestone.s")
    if(NOT BFE_STAGE0_REDSTONE)
        if(DEFINED ENV{BFE_STAGE0_REDSTONE} AND NOT "$ENV{BFE_STAGE0_REDSTONE}" STREQUAL "")
            set(BFE_STAGE0_REDSTONE "$ENV{BFE_STAGE0_REDSTONE}")
        elseif(EXISTS "${CMAKE_SOURCE_DIR}/seed/redstone")
            set(BFE_STAGE0_REDSTONE "${CMAKE_SOURCE_DIR}/seed/redstone")
        else()
            foreach(_stage0_candidate
                "${CMAKE_SOURCE_DIR}/../RedFountainEngine/build/linux-x11-release/bin/redstone"
                "${CMAKE_SOURCE_DIR}/../RedFountainEngine/build/linux-release/bin/redstone"
                "${CMAKE_SOURCE_DIR}/../RedFountainEngine/build/linux-headless-release/bin/redstone"
                "${CMAKE_SOURCE_DIR}/../RedFountainEngine/build/linux-debug/bin/redstone"
                "${CMAKE_SOURCE_DIR}/../RedFountainEngine/build/linux-x11/bin/redstone")
                if(EXISTS "${_stage0_candidate}")
                    set(BFE_STAGE0_REDSTONE "${_stage0_candidate}")
                    break()
                endif()
            endforeach()
        endif()
    endif()
    if(BFE_STAGE0_REDSTONE AND EXISTS "${BFE_STAGE0_REDSTONE}")
        set(BLUESTONE_STAGE0_DEP "${BFE_STAGE0_REDSTONE}")
    else()
        set(BLUESTONE_STAGE0_DEP "")
    endif()
    set(BLUESTONE_COMPILER_SOURCES
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/abi.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/reader.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/load.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/macro.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/eval.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/expand.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/core.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/resolve.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/ir.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/optimize.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/closure.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/targets.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/package.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/x86_64.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/x86_asm.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/elf64.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/aarch64_asm.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/aarch64.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/riscv_asm.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/riscv64.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/pe64.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/cli.beal
        ${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/bluestone.beal)
    set(BLUESTONE_BOOTSTRAP_OUT "${CMAKE_BINARY_DIR}/bluestone-bootstrap")
    add_custom_command(
        OUTPUT "${BLUESTONE_BIN}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/bin"
        COMMAND sh "${CMAKE_SOURCE_DIR}/tools/bootstrap_beal_compiler.sh"
                "${BFE_STAGE0_REDSTONE}" "${BLUESTONE_BOOTSTRAP_OUT}"
        COMMAND ${CMAKE_COMMAND} -E copy
                "${BLUESTONE_BOOTSTRAP_OUT}/bluestone" "${BLUESTONE_BIN}"
        COMMAND ${CMAKE_COMMAND} -E copy
                "${BLUESTONE_BOOTSTRAP_OUT}/bluestone.s" "${BLUESTONE_ASM}"
        DEPENDS ${BLUESTONE_COMPILER_SOURCES} ${BLUESTONE_STAGE0_DEP}
                "${CMAKE_SOURCE_DIR}/seed/SHA256SUMS"
                "${CMAKE_SOURCE_DIR}/seed/source.sha256"
                "${CMAKE_SOURCE_DIR}/seed/bluestone-stage0"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Bootstrapping Blue Stone Forge via REAL stage-0 + BEAL self-host (${BLUESTONE_BIN})"
        VERBATIM)
    if(BFE_BUILD_BLUESTONE)
        add_custom_target(bluestone ALL DEPENDS "${BLUESTONE_BIN}")
    else()
        add_custom_target(bluestone DEPENDS "${BLUESTONE_BIN}")
    endif()
    set(BFE_NATIVE_RUNTIME_BIN "${CMAKE_BINARY_DIR}/bin/bluestone-runtime-native")
    add_custom_command(
        OUTPUT "${BFE_NATIVE_RUNTIME_BIN}"
        COMMAND "${BLUESTONE_BIN}" --elf
                "${CMAKE_SOURCE_DIR}/beal/runtime/runtime_native.beal"
                "${BFE_NATIVE_RUNTIME_BIN}"
        COMMAND chmod +x "${BFE_NATIVE_RUNTIME_BIN}"
        DEPENDS bluestone
                "${BLUESTONE_BIN}"
                "${CMAKE_SOURCE_DIR}/beal/runtime/runtime_native.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/runtime.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/runtime_host.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/profile.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/visual_profiler.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/runtime_native_shims.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/svg.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/renderer3d_shapes.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/export_native.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/reader.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/load.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/expand.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/eval.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/rvm_runtime.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/x86_64.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/x86_asm.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/aarch64.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/aarch64_asm.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/riscv64.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/riscv_asm.beal"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Building native BEAL runtime image (${BFE_NATIVE_RUNTIME_BIN})"
        VERBATIM)
    add_custom_target(bluestone-runtime-native DEPENDS "${BFE_NATIVE_RUNTIME_BIN}")
    if(TARGET game)
        add_dependencies(game bluestone-runtime-native)
    endif()
    # Cross-build the Windows x64 runtime image from the Linux compiler so the
    # Windows host can use it (also staged as seed/bluestone-runtime-native-win64.exe).
    set(BFE_NATIVE_RUNTIME_WIN64_BIN "${CMAKE_BINARY_DIR}/bin/bluestone-runtime-native-win64.exe")
    add_custom_command(
        OUTPUT "${BFE_NATIVE_RUNTIME_WIN64_BIN}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/bin"
        COMMAND "${BLUESTONE_BIN}" --elf --target x86_64-windows-win64
                "${CMAKE_SOURCE_DIR}/beal/runtime/runtime_native.beal"
                "${BFE_NATIVE_RUNTIME_WIN64_BIN}"
        DEPENDS bluestone
                "${BLUESTONE_BIN}"
                "${CMAKE_SOURCE_DIR}/beal/runtime/runtime_native.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/runtime.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/runtime_host.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/profile.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/visual_profiler.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/runtime_native_shims.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/svg.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/renderer3d_shapes.beal"
                "${CMAKE_SOURCE_DIR}/beal/runtime/export_native.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/reader.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/load.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/expand.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/eval.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/rvm_runtime.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/x86_64.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/x86_asm.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/aarch64.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/aarch64_asm.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/riscv64.beal"
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/riscv_asm.beal"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Cross-building Windows x64 native BEAL runtime image"
        VERBATIM)
    add_custom_target(bluestone-runtime-native-win64
                      DEPENDS "${BFE_NATIVE_RUNTIME_WIN64_BIN}")
    add_custom_target(verify-bootstrap-seed
        COMMAND sh "${CMAKE_SOURCE_DIR}/tools/verify_bootstrap_seed.sh"
                "${CMAKE_SOURCE_DIR}/seed"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Verifying redstone/stage-0 bootstrap seed and reproduction"
        VERBATIM)
    add_test(NAME BootstrapSeedTest
             COMMAND sh "${CMAKE_SOURCE_DIR}/test/bootstrap_seed_test.sh")
    set_tests_properties(BootstrapSeedTest PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 30)
    add_custom_target(bluestone-test
        COMMAND sh "${CMAKE_SOURCE_DIR}/test/bluestone_cli_test.sh" "${BLUESTONE_BIN}"
        DEPENDS bluestone
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Testing Blue Stone Forge CLI"
        VERBATIM)
    add_custom_target(bluestone-parity
        COMMAND sh "${CMAKE_SOURCE_DIR}/test/bluestone_parity_test.sh"
                "$<TARGET_FILE:game>" "${BLUESTONE_BIN}"
        DEPENDS bluestone
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Running Blue Stone Forge parity suite"
        VERBATIM)
    if(BFE_BUILD_BLUESTONE)
        add_test(NAME BlueStoneCliTest
                 COMMAND sh "${CMAKE_SOURCE_DIR}/test/bluestone_cli_test.sh" "${BLUESTONE_BIN}")
        set_tests_properties(BlueStoneCliTest PROPERTIES
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 240)
        add_test(NAME BlueStoneParityTest
                 COMMAND sh "${CMAKE_SOURCE_DIR}/test/bluestone_parity_test.sh"
                         "$<TARGET_FILE:game>" "${BLUESTONE_BIN}")
        set_tests_properties(BlueStoneParityTest PROPERTIES
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 360)
        find_program(BFE_QEMU_AARCH64 NAMES qemu-aarch64 qemu-aarch64-static)
        if(BFE_QEMU_AARCH64)
            add_test(NAME BlueStoneAarch64CliTest
                     COMMAND sh "${CMAKE_SOURCE_DIR}/test/bluestone_aarch64_cli_test.sh"
                             "${BLUESTONE_BIN}" "${BFE_QEMU_AARCH64}")
            set_tests_properties(BlueStoneAarch64CliTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 300)
        endif()
        find_program(BFE_QEMU_RISCV64 NAMES qemu-riscv64 qemu-riscv64-static)
        if(BFE_QEMU_RISCV64)
            add_test(NAME BlueStoneRiscv64CliTest
                     COMMAND sh "${CMAKE_SOURCE_DIR}/test/bluestone_riscv64_cli_test.sh"
                             "${BLUESTONE_BIN}" "${BFE_QEMU_RISCV64}")
            set_tests_properties(BlueStoneRiscv64CliTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 420)
        endif()
        find_program(BFE_WINE NAMES wine wine64)
        if(BFE_WINE)
            add_test(NAME BlueStoneWindowsCliTest
                     COMMAND sh "${CMAKE_SOURCE_DIR}/test/bluestone_windows_cli_test.sh"
                             "${BLUESTONE_BIN}" "${BFE_WINE}")
            set_tests_properties(BlueStoneWindowsCliTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 420)
        endif()
        find_program(BFE_AARCH64_CC NAMES aarch64-linux-gnu-gcc)
        if(BFE_QEMU_AARCH64 AND BFE_AARCH64_CC)
            if(DEFINED ENV{AARCH64_SYSROOT} AND NOT "$ENV{AARCH64_SYSROOT}" STREQUAL "")
                set(BFE_AARCH64_SYSROOT "$ENV{AARCH64_SYSROOT}")
            else()
                set(BFE_AARCH64_SYSROOT "/usr/aarch64-linux-gnu")
            endif()
            add_test(NAME BlueStoneWindowsArm64CliTest
                     COMMAND sh "${CMAKE_SOURCE_DIR}/test/bluestone_windows_arm64_cli_test.sh"
                             "${BLUESTONE_BIN}" "${BFE_AARCH64_CC}"
                             "${BFE_QEMU_AARCH64}" "${BFE_AARCH64_SYSROOT}")
            set_tests_properties(BlueStoneWindowsArm64CliTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 420)
        endif()
    endif()
else()
    message(STATUS "Blue Stone Forge CLI target requires Linux x86-64; skipping")
endif()

# Windows x86-64 host: stage the prebuilt PE native runtime image next to the
# host executable (bin/ is found from MSVC's <config>/game.exe via ../bin).
if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(BFE_WINDOWS_RUNTIME_IMAGE "" CACHE FILEPATH
        "Prebuilt Windows x64 native BEAL runtime image (PE)")
    set(_bfe_win_runtime "")
    if(BFE_WINDOWS_RUNTIME_IMAGE AND EXISTS "${BFE_WINDOWS_RUNTIME_IMAGE}")
        set(_bfe_win_runtime "${BFE_WINDOWS_RUNTIME_IMAGE}")
    elseif(DEFINED ENV{BFE_WINDOWS_RUNTIME_IMAGE} AND EXISTS "$ENV{BFE_WINDOWS_RUNTIME_IMAGE}")
        set(_bfe_win_runtime "$ENV{BFE_WINDOWS_RUNTIME_IMAGE}")
    elseif(EXISTS "${CMAKE_SOURCE_DIR}/seed/bluestone-runtime-native-win64.exe")
        set(_bfe_win_runtime "${CMAKE_SOURCE_DIR}/seed/bluestone-runtime-native-win64.exe")
    elseif(EXISTS "${CMAKE_BINARY_DIR}/bin/bluestone-runtime-native-win64.exe")
        set(_bfe_win_runtime "${CMAKE_BINARY_DIR}/bin/bluestone-runtime-native-win64.exe")
    else()
        message(FATAL_ERROR
            "Windows build needs a native BEAL runtime PE image. "
            "Set -DBFE_WINDOWS_RUNTIME_IMAGE=<bluestone-runtime-native-win64.exe> "
            "(or build the bluestone-runtime-native-win64 CMake target on Linux).")
    endif()
    set(BFE_NATIVE_RUNTIME_BIN "${CMAKE_BINARY_DIR}/bin/bluestone-runtime-native.exe")
    add_custom_command(
        OUTPUT "${BFE_NATIVE_RUNTIME_BIN}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/bin"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${_bfe_win_runtime}" "${BFE_NATIVE_RUNTIME_BIN}"
        DEPENDS "${_bfe_win_runtime}"
        COMMENT "Staging Windows x64 native BEAL runtime image"
        VERBATIM)
    add_custom_target(bluestone-runtime-native DEPENDS "${BFE_NATIVE_RUNTIME_BIN}")
    if(TARGET game)
        add_dependencies(game bluestone-runtime-native)
    endif()
endif()

# Android emulator/device smoke-test APK (x86_64 and arm64-v8a). The engine
# uses a target-matched fixed-address BSF runtime image; Android packages it
# with SDL3, the BEAL runtime image, engine libraries, and an app-private
# extracted asset tree.
if(ANDROID)
    include(cmake/BfeAndroid.cmake)
    bfe_configure_android_apk()
endif()
