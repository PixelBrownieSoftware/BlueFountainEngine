# Android emulator/device smoke-test APK packaging.
#
# The engine's native host supports fixed-address x86_64 and AArch64 BSF
# runtime images. This module packages an x86_64 or arm64-v8a SDL3 Activity
# APK using the Android SDK build-tools directly
# (aapt2/javac/jar/d8/zipalign/apksigner), avoiding a Gradle dependency for
# CI/emulator smoke tests.

set(BFE_ANDROID_PACKAGE "org.bluefountain.smoke" CACHE STRING
    "Android application id for the BFE smoke-test APK")
set(BFE_ANDROID_RUNTIME_IMAGE "" CACHE FILEPATH
    "Prebuilt bluestone-runtime-native image for ANDROID_ABI to bundle in the APK")
set(BFE_ANDROID_PROJECT "" CACHE STRING
    "Optional project directory, manifest.beal, or .beal file to bundle instead of the smoke world")
set(BFE_ANDROID_OUTPUT_NAME "bfe-android-smoke" CACHE STRING
    "Output APK file base name under the Android build directory")
set(BFE_ANDROID_SCREEN_ORIENTATION "sensorLandscape" CACHE STRING
    "Android Activity screenOrientation (sensorLandscape allows only landscape rotations)")

function(_bfe_android_find_sdk_tools)
    if(DEFINED ENV{ANDROID_HOME} AND NOT "$ENV{ANDROID_HOME}" STREQUAL "")
        set(_sdk "$ENV{ANDROID_HOME}")
    elseif(DEFINED ENV{ANDROID_SDK_ROOT} AND NOT "$ENV{ANDROID_SDK_ROOT}" STREQUAL "")
        set(_sdk "$ENV{ANDROID_SDK_ROOT}")
    elseif(DEFINED ANDROID_HOME AND NOT "${ANDROID_HOME}" STREQUAL "")
        set(_sdk "${ANDROID_HOME}")
    else()
        message(FATAL_ERROR "Android build requires ANDROID_HOME or ANDROID_SDK_ROOT")
    endif()

    file(GLOB _platforms LIST_DIRECTORIES true "${_sdk}/platforms/android-*")
    if(NOT _platforms)
        message(FATAL_ERROR "No Android platform found under ${_sdk}/platforms")
    endif()
    list(SORT _platforms)
    list(GET _platforms -1 _platform_root)
    set(_platform_jar "${_platform_root}/android.jar")
    if(NOT EXISTS "${_platform_jar}")
        message(FATAL_ERROR "Android platform jar not found: ${_platform_jar}")
    endif()

    file(GLOB _build_tools LIST_DIRECTORIES true "${_sdk}/build-tools/*")
    set(_bt "")
    foreach(_dir IN LISTS _build_tools)
        if(EXISTS "${_dir}/aapt2" AND EXISTS "${_dir}/d8" AND
           EXISTS "${_dir}/zipalign" AND EXISTS "${_dir}/apksigner")
            list(APPEND _bt "${_dir}")
        endif()
    endforeach()
    if(NOT _bt)
        message(FATAL_ERROR "Android build-tools with aapt2/d8/zipalign/apksigner not found under ${_sdk}/build-tools")
    endif()
    list(SORT _bt)
    list(GET _bt -1 _bt_root)

    find_program(BFE_ANDROID_ZIP NAMES zip REQUIRED)
    find_program(BFE_ANDROID_KEYTOOL NAMES keytool
        HINTS "$ENV{JAVA_HOME}/bin" "${Java_JAVA_EXECUTABLE}" PATH)
    if(NOT BFE_ANDROID_KEYTOOL)
        message(FATAL_ERROR "keytool not found; set JAVA_HOME to a JDK")
    endif()
    find_program(BFE_ANDROID_ADB NAMES adb HINTS "${_sdk}/platform-tools")
    if(NOT BFE_ANDROID_ADB)
        set(BFE_ANDROID_ADB "${_sdk}/platform-tools/adb")
    endif()

    set(BFE_ANDROID_PLATFORM_JAR "${_platform_jar}" PARENT_SCOPE)
    set(BFE_ANDROID_AAPT2 "${_bt_root}/aapt2" PARENT_SCOPE)
    set(BFE_ANDROID_D8 "${_bt_root}/d8" PARENT_SCOPE)
    set(BFE_ANDROID_ZIPALIGN "${_bt_root}/zipalign" PARENT_SCOPE)
    set(BFE_ANDROID_APKSIGNER "${_bt_root}/apksigner" PARENT_SCOPE)
endfunction()

function(_bfe_android_validate_runtime_image path expected_machine)
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "BFE_ANDROID_RUNTIME_IMAGE does not exist: ${path}")
    endif()
    file(READ "${path}" _magic OFFSET 0 LIMIT 4 HEX)
    file(READ "${path}" _machine OFFSET 18 LIMIT 2 HEX)
    string(TOLOWER "${_magic}" _magic)
    string(TOLOWER "${_machine}" _machine)
    if(NOT _magic STREQUAL "7f454c46")
        message(FATAL_ERROR "BFE_ANDROID_RUNTIME_IMAGE is not an ELF image: ${path}")
    endif()
    if(NOT "${_machine}" STREQUAL "${expected_machine}")
        message(FATAL_ERROR
            "BFE_ANDROID_RUNTIME_IMAGE has ELF machine ${_machine}, expected "
            "${expected_machine} for ANDROID_ABI=${ANDROID_ABI}: ${path}")
    endif()
endfunction()

function(bfe_configure_android_apk)
    if(ANDROID_ABI STREQUAL "x86_64")
        set(_bluestone_target "")
        set(_runtime_label "x86_64")
        set(_expected_elf_machine "3e00") # EM_X86_64, little-endian
    elseif(ANDROID_ABI STREQUAL "arm64-v8a")
        set(_bluestone_target "aarch64-linux")
        set(_runtime_label "AArch64")
        set(_expected_elf_machine "b700") # EM_AARCH64, little-endian
    else()
        message(FATAL_ERROR
            "BFE Android smoke packaging supports ANDROID_ABI=x86_64 or arm64-v8a; "
            "got ANDROID_ABI=${ANDROID_ABI}")
    endif()
    if(NOT TARGET SDL3-shared OR NOT TARGET SDL3::Jar)
        message(FATAL_ERROR
            "Android APK needs SDL3 shared library and Java jar target; "
            "ensure SDL3 is fetched with SDL_SHARED=ON and SDL_ANDROID_JAR=ON, "
            "and set JAVA_HOME to a JDK")
    endif()

    find_package(Java REQUIRED)
    if(NOT Java_JAVAC_EXECUTABLE OR NOT Java_JAR_EXECUTABLE)
        message(FATAL_ERROR "javac/jar not found; set JAVA_HOME to a JDK")
    endif()
    _bfe_android_find_sdk_tools()

    # Build a fresh target-ABI runtime image with the host bluestone compiler
    # when no explicit image was supplied.
    set(_runtime_target "")
    if(NOT BFE_ANDROID_RUNTIME_IMAGE)
        set(_host_bluestone_candidates
            "${CMAKE_SOURCE_DIR}/build/linux-headless-release/bin/bluestone"
            "${CMAKE_SOURCE_DIR}/build/bin/bluestone"
            "${CMAKE_SOURCE_DIR}/build/bluestone"
            "$ENV{BFE_HOST_BLUESTONE}")
        set(_host_bluestone "")
        foreach(_candidate IN LISTS _host_bluestone_candidates)
            if(_candidate AND EXISTS "${_candidate}")
                set(_host_bluestone "${_candidate}")
                break()
            endif()
        endforeach()
        if(NOT _host_bluestone)
            message(FATAL_ERROR
                "Android APK needs a ${_runtime_label} bluestone-runtime-native image. "
                "Build the host project first (cmake --build --preset linux-headless-release --target bluestone-runtime-native) "
                "or pass -DBFE_ANDROID_RUNTIME_IMAGE=/path/to/bluestone-runtime-native.")
        endif()
        set(_bluestone_target_args "")
        if(_bluestone_target)
            list(APPEND _bluestone_target_args --target "${_bluestone_target}")
        endif()
        set(_generated_runtime "${CMAKE_BINARY_DIR}/android-runtime/bluestone-runtime-native")
        file(GLOB_RECURSE _runtime_sources
            "${CMAKE_SOURCE_DIR}/beal/runtime/*.beal"
            "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/*.beal")
        add_custom_command(
            OUTPUT "${_generated_runtime}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/android-runtime"
            COMMAND "${_host_bluestone}" --elf ${_bluestone_target_args}
                    "${CMAKE_SOURCE_DIR}/beal/runtime/runtime_native.beal"
                    "${_generated_runtime}"
            COMMAND chmod +x "${_generated_runtime}"
            DEPENDS ${_runtime_sources} "${_host_bluestone}"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            COMMENT "Building ${_runtime_label} native BEAL runtime image for Android"
            VERBATIM)
        add_custom_target(bfe-android-runtime DEPENDS "${_generated_runtime}")
        set(BFE_ANDROID_RUNTIME_IMAGE "${_generated_runtime}")
        set(_runtime_target bfe-android-runtime)
    else()
        _bfe_android_validate_runtime_image("${BFE_ANDROID_RUNTIME_IMAGE}"
                                            "${_expected_elf_machine}")
    endif()

    set(_stage_root "${CMAKE_BINARY_DIR}/android-assets")
    set(_stage_stamp "${_stage_root}/.stamp")

    # Select the project staged into assets/bfe. By default this is the
    # android-smoke-world fixture; BFE_ANDROID_PROJECT can bundle a real BEAL
    # demo or world instead.
    set(_project_arg "android-smoke-world")
    set(_project_stage_commands
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${CMAKE_SOURCE_DIR}/test/fixtures/android-smoke-world"
                "${_stage_root}/android-smoke-world")
    file(GLOB_RECURSE _project_depends
        "${CMAKE_SOURCE_DIR}/test/fixtures/android-smoke-world/*")
    if(BFE_ANDROID_PROJECT)
        get_filename_component(_project_abs "${BFE_ANDROID_PROJECT}" ABSOLUTE
                               BASE_DIR "${CMAKE_SOURCE_DIR}")
        if(NOT EXISTS "${_project_abs}")
            message(FATAL_ERROR "BFE_ANDROID_PROJECT does not exist: ${BFE_ANDROID_PROJECT}")
        endif()
        file(RELATIVE_PATH _project_rel "${CMAKE_SOURCE_DIR}" "${_project_abs}")
        string(REPLACE "\\" "/" _project_rel "${_project_rel}")
        if(IS_DIRECTORY "${_project_abs}")
            if(NOT _project_rel MATCHES "^\\.\\.")
                set(_project_arg "${_project_rel}")
                set(_project_stage_commands
                    COMMAND "${CMAKE_COMMAND}" -E copy_directory
                            "${_project_abs}" "${_stage_root}/${_project_rel}")
            else()
                set(_project_arg "project")
                set(_project_stage_commands
                    COMMAND "${CMAKE_COMMAND}" -E copy_directory
                            "${_project_abs}" "${_stage_root}/project")
            endif()
            file(GLOB_RECURSE _project_depends "${_project_abs}/*")
        elseif(NOT _project_rel MATCHES "^\\.\\.")
            # Repo file: preserve its path and stage the top-level repo folder
            # so sibling assets (demos, levels, PNGs) are available in the bundle.
            set(_project_arg "${_project_rel}")
            string(FIND "${_project_rel}" "/" _project_slash)
            if(_project_slash GREATER 0)
                string(SUBSTRING "${_project_rel}" 0 ${_project_slash} _project_top)
                set(_project_stage_commands
                    COMMAND "${CMAKE_COMMAND}" -E copy_directory
                            "${CMAKE_SOURCE_DIR}/${_project_top}"
                            "${_stage_root}/${_project_top}")
                file(GLOB_RECURSE _project_depends
                    "${CMAKE_SOURCE_DIR}/${_project_top}/*")
            else()
                set(_project_stage_commands
                    COMMAND "${CMAKE_COMMAND}" -E copy
                            "${_project_abs}" "${_stage_root}/${_project_rel}")
                set(_project_depends "${_project_abs}")
            endif()
        else()
            # External entry file: stage its containing folder so sibling
            # libraries/assets stay available in the APK bundle. If the folder
            # is a manifest world, launch the manifest so listed files and the
            # project-file root match the normal desktop world launch.
            get_filename_component(_project_name "${_project_abs}" NAME)
            get_filename_component(_project_parent "${_project_abs}" DIRECTORY)
            if(EXISTS "${_project_parent}/manifest.beal")
                set(_project_arg "project")
                set(_project_depends "${_project_parent}/manifest.beal")
            else()
                set(_project_arg "project/${_project_name}")
                set(_project_depends "${_project_abs}")
            endif()
            set(_project_stage_commands
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${_stage_root}/project"
                COMMAND "${CMAKE_COMMAND}" -E copy_directory
                        "${_project_parent}" "${_stage_root}/project")
            file(GLOB_RECURSE _project_tree_depends "${_project_parent}/*")
            list(APPEND _project_depends ${_project_tree_depends})
        endif()
    endif()

    # Stage the engine runtime/project assets under build/android-assets/bfe.
    file(GLOB_RECURSE _asset_depends
        "${CMAKE_SOURCE_DIR}/beal/*"
        "${CMAKE_SOURCE_DIR}/examples/lib/*"
        "${CMAKE_SOURCE_DIR}/examples/config/*"
        "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge/*")
    list(APPEND _asset_depends
        ${_project_depends}
        "${CMAKE_SOURCE_DIR}/blue_fountain_pull.beal"
        "${BFE_ANDROID_RUNTIME_IMAGE}")
    add_custom_command(
        OUTPUT "${_stage_stamp}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_stage_root}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory
                "${_stage_root}/runtime" "${_stage_root}/examples"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${CMAKE_SOURCE_DIR}/beal" "${_stage_root}/beal"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${CMAKE_SOURCE_DIR}/examples/lib" "${_stage_root}/examples/lib"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${CMAKE_SOURCE_DIR}/examples/config" "${_stage_root}/examples/config"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${CMAKE_SOURCE_DIR}/compiler/bluestoneforge"
                "${_stage_root}/compiler/bluestoneforge"
        COMMAND "${CMAKE_COMMAND}" -E copy
                "${CMAKE_SOURCE_DIR}/blue_fountain_pull.beal"
                "${_stage_root}/blue_fountain_pull.beal"
        ${_project_stage_commands}
        COMMAND "${CMAKE_COMMAND}" -E copy "${BFE_ANDROID_RUNTIME_IMAGE}"
                "${_stage_root}/runtime/bluestone-runtime-native"
        COMMAND "${CMAKE_COMMAND}" -E touch "${_stage_stamp}"
        DEPENDS ${_asset_depends}
        COMMENT "Staging Android asset bundle"
        VERBATIM)
    add_custom_target(bfe-android-assets DEPENDS "${_stage_stamp}")
    if(_runtime_target)
        add_dependencies(bfe-android-assets ${_runtime_target})
    endif()

    set(_android_build "${CMAKE_BINARY_DIR}/android")
    set(ANDROID_PACKAGE "${BFE_ANDROID_PACKAGE}")
    set(ANDROID_SCREEN_ORIENTATION "${BFE_ANDROID_SCREEN_ORIENTATION}")
    string(REPLACE "." "/" _package_path "${ANDROID_PACKAGE}")
    set(_manifest "${_android_build}/AndroidManifest.xml")
    set(_manifest_template "${CMAKE_SOURCE_DIR}/android/AndroidManifest.xml.cmake")
    configure_file("${_manifest_template}" "${_manifest}" @ONLY)

    set(_java_dir "${_android_build}/java/${_package_path}")
    set(_activity_java "${_java_dir}/BfeActivity.java")
    set(BFE_ANDROID_PROJECT_ARG "${_project_arg}")
    configure_file("${CMAKE_SOURCE_DIR}/android/java/BfeActivity.java.cmake"
                   "${_activity_java}" @ONLY)

    set(_compiled_res "${_android_build}/compiled-res.zip")
    add_custom_command(
        OUTPUT "${_compiled_res}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_android_build}"
        COMMAND "${BFE_ANDROID_AAPT2}" compile --dir
                "${CMAKE_SOURCE_DIR}/android/res" -o "${_compiled_res}"
        DEPENDS "${CMAKE_SOURCE_DIR}/android/res/values/strings.xml"
        COMMENT "Compiling Android resources"
        VERBATIM)

    set(_base_apk "${_android_build}/base.apk")
    set(_gen_dir "${_android_build}/gen")
    set(_gen_r_java "${_gen_dir}/${_package_path}/R.java")
    add_custom_command(
        OUTPUT "${_base_apk}" "${_gen_r_java}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_gen_dir}"
        COMMAND "${BFE_ANDROID_AAPT2}" link
                -o "${_base_apk}"
                -I "${BFE_ANDROID_PLATFORM_JAR}"
                --manifest "${_manifest}"
                --java "${_gen_dir}"
                --min-sdk-version 24
                --target-sdk-version 36
                --debug-mode
                "${_compiled_res}"
        DEPENDS "${_manifest}" "${_compiled_res}" "${_manifest_template}"
        COMMENT "Linking Android manifest/resources"
        VERBATIM)

    set(_classes_dir "${_android_build}/classes")
    set(_app_jar "${_android_build}/bfe-smoke-app.jar")
    add_custom_command(
        OUTPUT "${_app_jar}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_classes_dir}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_classes_dir}"
        COMMAND "${Java_JAVAC_EXECUTABLE}"
                -encoding UTF-8 -source 8 -target 8
                -bootclasspath "${BFE_ANDROID_PLATFORM_JAR}"
                -classpath "${BFE_ANDROID_PLATFORM_JAR}:$<TARGET_PROPERTY:SDL3::Jar,JAR_FILE>"
                -d "${_classes_dir}"
                "${_activity_java}" "${_gen_r_java}"
        COMMAND "${Java_JAR_EXECUTABLE}" cf "${_app_jar}"
                -C "${_classes_dir}" .
        DEPENDS "${_activity_java}" "${_gen_r_java}" "${_base_apk}" SDL3-jar
        COMMENT "Compiling Android Java activity"
        VERBATIM)

    set(_dex_dir "${_android_build}/dex")
    set(_classes_dex "${_dex_dir}/classes.dex")
    add_custom_command(
        OUTPUT "${_classes_dex}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_dex_dir}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_dex_dir}"
        COMMAND "${BFE_ANDROID_D8}" --lib "${BFE_ANDROID_PLATFORM_JAR}"
                --output "${_dex_dir}"
                "${_app_jar}" "$<TARGET_PROPERTY:SDL3::Jar,JAR_FILE>"
        DEPENDS "${_app_jar}" SDL3-jar
        COMMENT "Dexing Android Java classes"
        VERBATIM)

    set(_apk_stage "${_android_build}/apk-stage")
    set(_unaligned_apk "${_android_build}/unaligned.apk")
    add_custom_command(
        OUTPUT "${_unaligned_apk}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_apk_stage}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory
                "${_apk_stage}/lib/${ANDROID_ABI}" "${_apk_stage}/assets"
        COMMAND "${CMAKE_COMMAND}" -E copy "${_base_apk}" "${_unaligned_apk}"
        COMMAND "${BFE_ANDROID_ZIP}" -q -j "${_unaligned_apk}" "${_classes_dex}"
        COMMAND "${CMAKE_COMMAND}" -E copy
                "$<TARGET_FILE:SDL3-shared>"
                "${_apk_stage}/lib/${ANDROID_ABI}/$<TARGET_FILE_NAME:SDL3-shared>"
        COMMAND "${CMAKE_COMMAND}" -E copy
                "$<TARGET_FILE:game>"
                "${_apk_stage}/lib/${ANDROID_ABI}/$<TARGET_FILE_NAME:game>"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${_stage_root}" "${_apk_stage}/assets/bfe"
        COMMAND "${CMAKE_COMMAND}" -E chdir "${_apk_stage}"
                "${BFE_ANDROID_ZIP}" -q -r "${_unaligned_apk}" lib assets
        DEPENDS "${_base_apk}" "${_classes_dex}" "${_stage_stamp}"
                SDL3-shared game
        COMMENT "Packaging Android APK (native libs + assets)"
        VERBATIM)

    set(_aligned_apk "${_android_build}/aligned.apk")
    add_custom_command(
        OUTPUT "${_aligned_apk}"
        COMMAND "${BFE_ANDROID_ZIPALIGN}" -f 4 "${_unaligned_apk}" "${_aligned_apk}"
        DEPENDS "${_unaligned_apk}"
        COMMENT "Aligning Android APK"
        VERBATIM)

    set(_keystore "${_android_build}/debug.keystore")
    add_custom_command(
        OUTPUT "${_keystore}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_android_build}"
        COMMAND "${BFE_ANDROID_KEYTOOL}" -genkey -keystore "${_keystore}"
                -storepass android -alias androiddebugkey -keypass android
                -keyalg RSA -keysize 2048 -validity 10000
                -dname "C=US, O=Android, CN=Android Debug"
        COMMENT "Creating Android debug keystore"
        VERBATIM)

    set(_final_apk "${_android_build}/${BFE_ANDROID_OUTPUT_NAME}.apk")
    add_custom_command(
        OUTPUT "${_final_apk}"
        COMMAND "${BFE_ANDROID_APKSIGNER}" sign
                --ks "${_keystore}" --ks-pass pass:android --key-pass pass:android
                --out "${_final_apk}" "${_aligned_apk}"
        DEPENDS "${_aligned_apk}" "${_keystore}"
        COMMENT "Signing Android smoke APK"
        VERBATIM)

    add_custom_target(bfe-android-apk DEPENDS "${_final_apk}")
    if(BFE_ANDROID_ADB AND EXISTS "${BFE_ANDROID_ADB}")
        add_custom_target(bfe-android-install
            COMMAND "${BFE_ANDROID_ADB}" install -r -d --streaming "${_final_apk}"
            DEPENDS bfe-android-apk
            COMMENT "Installing BFE Android smoke APK")
        add_custom_target(bfe-android-start
            COMMAND "${BFE_ANDROID_ADB}" shell am start-activity -S -n
                    "${BFE_ANDROID_PACKAGE}/.BfeActivity"
            DEPENDS bfe-android-install
            COMMENT "Starting BFE Android smoke Activity")
        add_custom_target(bfe-android-run DEPENDS bfe-android-start)
    endif()
    set(BFE_ANDROID_APK_PATH "${_final_apk}" PARENT_SCOPE)
    set(BFE_ANDROID_APK_PATH "${_final_apk}" CACHE INTERNAL "Built BFE Android smoke APK path")
endfunction()
