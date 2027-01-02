# Gunmod extension build contract.
# Gameplay remains server-authoritative; weapon metadata and shared prediction are also compiled for the client.

set_property(GLOBAL PROPERTY GUNMOD_EXTENSION_ROOT
    "${CMAKE_CURRENT_LIST_DIR}/../port/gunmod")

set_property(GLOBAL PROPERTY GUNMOD_EXTENSION_REPO_ROOT
    "${CMAKE_CURRENT_LIST_DIR}/..")

function(_gunmod_attach_extension_targets)
    get_property(_gunmod_root GLOBAL PROPERTY GUNMOD_EXTENSION_ROOT)
    if(NOT IS_DIRECTORY "${_gunmod_root}")
        message(FATAL_ERROR "Gunmod extension root does not exist: ${_gunmod_root}")
    endif()

    set(_gunmod_client_sources
        "${_gunmod_root}/gunmod_client_weapons.cpp"
        "${_gunmod_root}/buildblock_client.cpp"
    )

    set(_gunmod_server_sources
        "${_gunmod_root}/ar2.cpp"
        "${_gunmod_root}/big_cock.cpp"
        "${_gunmod_root}/gunmod_rules.cpp"
        "${_gunmod_root}/multiplayer_modes.cpp"
        "${_gunmod_root}/zombie_mode.cpp"
        "${_gunmod_root}/ctf_mode.cpp"
        "${_gunmod_root}/ctf_entities.cpp"
        "${_gunmod_root}/ctf_powerups.cpp"
        "${_gunmod_root}/gunmod_mod_identity.cpp"
        "${_gunmod_root}/gunmod_entity_registry.cpp"
        "${_gunmod_root}/gunmod_script_entity.cpp"
        "${_gunmod_root}/coop.cpp"
        "${_gunmod_root}/coop_checkpoint_state.cpp"
        "${_gunmod_root}/prop.cpp"
        "${_gunmod_root}/buildblock.cpp"
        "${_gunmod_root}/gravgun.cpp"
        "${_gunmod_root}/ar2ball.cpp"
        "${_gunmod_root}/volumetric_light.cpp"
        "${_gunmod_root}/ar2_ammo.cpp"
        "${_gunmod_root}/ar2_server.cpp"
        "${_gunmod_root}/big_cock_ammo.cpp"
        "${_gunmod_root}/flying_crowbar.cpp"
        "${_gunmod_root}/bottle.cpp"
        "${_gunmod_root}/gmgrenade.cpp"
        "${_gunmod_root}/gateofbabylon.cpp"
        "${_gunmod_root}/portalgun.cpp"
        "${_gunmod_root}/jumpkit.cpp"
        "${_gunmod_root}/bot_drop_memory.cpp"
        "${_gunmod_root}/bot_cliff_behavior.cpp"
        "${_gunmod_root}/bot_panic_fall.cpp"
        "${_gunmod_root}/bot_chat_lines.cpp"
        "${_gunmod_root}/bot_chat_interaction.cpp"
        "${_gunmod_root}/bot_collision.cpp"
        "${_gunmod_root}/bot_singleplayer.cpp"
        "${_gunmod_root}/bot_ai.cpp"
        "${_gunmod_root}/jumpkit_shared.cpp"
    )

    foreach(_source IN LISTS _gunmod_server_sources _gunmod_client_sources)
        if(NOT EXISTS "${_source}")
            message(FATAL_ERROR "Gunmod server source listed for build is missing: ${_source}")
        endif()
    endforeach()

    if(NOT TARGET server)
        message(FATAL_ERROR "Featureful server target missing before Gunmod injection.")
    endif()
    if(NOT TARGET client)
        message(FATAL_ERROR "Featureful client target missing before Gunmod metadata injection.")
    endif()

    target_sources(server PRIVATE ${_gunmod_server_sources})
    target_sources(client PRIVATE ${_gunmod_client_sources})
    target_include_directories(server PRIVATE
        "${_gunmod_root}" "${CMAKE_SOURCE_DIR}/dlls"
        "${CMAKE_SOURCE_DIR}/dlls/wpn_shared" "${CMAKE_SOURCE_DIR}/common"
        "${CMAKE_SOURCE_DIR}/engine" "${CMAKE_SOURCE_DIR}/pm_shared"
        "${CMAKE_SOURCE_DIR}/game_shared" "${CMAKE_SOURCE_DIR}/public")
    target_include_directories(client PRIVATE
        "${_gunmod_root}" "${CMAKE_SOURCE_DIR}/dlls"
        "${CMAKE_SOURCE_DIR}/dlls/wpn_shared" "${CMAKE_SOURCE_DIR}/common"
        "${CMAKE_SOURCE_DIR}/engine" "${CMAKE_SOURCE_DIR}/pm_shared"
        "${CMAKE_SOURCE_DIR}/game_shared" "${CMAKE_SOURCE_DIR}/public")
    target_compile_definitions(server PRIVATE GUNMOD_EXTENSION_BUILD=1 GUNMOD_EXTENSION_SERVER=1)
    target_compile_definitions(client PRIVATE GUNMOD_EXTENSION_BUILD=1 GUNMOD_EXTENSION_CLIENT=1)

    # Build one tiny server entry library per mod. Each one depends on the
    # single canonical Featureful/Gunmod server target; Android packages all
    # externalNativeBuild shared targets into lib/<abi>, so these are present
    # in the installed APK rather than only in a CI artifact.
    if(CMAKE_SYSTEM_NAME STREQUAL "Android")
        if(CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
            set(_gunmod_server_suffix "arm64")
        elseif(CMAKE_ANDROID_ARCH_ABI STREQUAL "armeabi-v7a")
            set(_gunmod_server_suffix "arm")
        elseif(CMAKE_ANDROID_ARCH_ABI STREQUAL "x86")
            set(_gunmod_server_suffix "x86")
        elseif(CMAKE_ANDROID_ARCH_ABI STREQUAL "x86_64")
            set(_gunmod_server_suffix "x86_64")
        else()
            message(FATAL_ERROR "Unsupported Android ABI for Gunmod server shims: ${CMAKE_ANDROID_ARCH_ABI}")
        endif()

        get_property(_gunmod_repo_root GLOBAL PROPERTY GUNMOD_EXTENSION_REPO_ROOT)
        set(_gunmod_server_library "libhl_android_${_gunmod_server_suffix}.so")
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        set(_gunmod_android_api "21")
        if(CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
            set(_gunmod_android_target "aarch64-linux-android${_gunmod_android_api}")
        elseif(CMAKE_ANDROID_ARCH_ABI STREQUAL "armeabi-v7a")
            set(_gunmod_android_target "armv7a-linux-androideabi${_gunmod_android_api}")
        elseif(CMAKE_ANDROID_ARCH_ABI STREQUAL "x86")
            set(_gunmod_android_target "i686-linux-android${_gunmod_android_api}")
        else()
            set(_gunmod_android_target "x86_64-linux-android${_gunmod_android_api}")
        endif()

        foreach(_mod IN ITEMS opfor bshift spirit)
            set(_shim_target "gunmod_server_shim_${_mod}")
            add_library(${_shim_target} SHARED "${_gunmod_root}/mod_library_shim.c")
            target_include_directories(${_shim_target} PRIVATE "${_gunmod_root}")
            if(_mod STREQUAL "opfor")
                set(_gunmod_mod_identity 1)
            elseif(_mod STREQUAL "bshift")
                set(_gunmod_mod_identity 2)
            else()
                set(_gunmod_mod_identity 3)
            endif()
            target_compile_definitions(${_shim_target} PRIVATE
                GUNMOD_SHIM_MOD_ID=${_gunmod_mod_identity}
                GUNMOD_SERVER_LIBRARY_NAME=\"${_gunmod_server_library}\")
            target_link_libraries(${_shim_target} PRIVATE server dl)
            # Keep the dollar sign escaped through CMake's generated shell
            # command. The Android linker must emit a literal DT_RUNPATH of
            # [$ORIGIN], not expand an empty shell variable and silently omit it.
            target_link_options(${_shim_target} PRIVATE
                "-Wl,--no-as-needed"
            )
            set_target_properties(${_shim_target} PROPERTIES
                OUTPUT_NAME "${_mod}_android_${_gunmod_server_suffix}"
                BUILD_RPATH "$ORIGIN"
                INSTALL_RPATH "$ORIGIN"
            )
            # CMake's Android/Ninja link path can shell-expand $ORIGIN. Re-link
            # after the target is built using subprocess (no shell) so the
            # packaged shim always carries the literal runtime token.
            add_custom_command(TARGET ${_shim_target} POST_BUILD
                COMMAND "${Python3_EXECUTABLE}"
                    "${_gunmod_repo_root}/scripts/relink-android-mod-shim.py"
                    --clang "${CMAKE_C_COMPILER}"
                    --target "${_gunmod_android_target}"
                    --sysroot "${CMAKE_SYSROOT}"
                    --include-dir "${_gunmod_root}"
                    --source "${_gunmod_root}/mod_library_shim.c"
                    --server "$<TARGET_FILE:server>"
                    --output "$<TARGET_FILE:${_shim_target}>"
                    --mod-id "${_gunmod_mod_identity}"
                VERBATIM
            )
        endforeach()
    endif()

    message(STATUS "Gunmod server sources: ${_gunmod_server_sources}")
    message(STATUS "Gunmod client metadata/shared-prediction sources: ${_gunmod_client_sources}")
endfunction()

get_property(_gunmod_deferred GLOBAL PROPERTY GUNMOD_EXTENSION_DEFERRED)
if(NOT _gunmod_deferred)
    set_property(GLOBAL PROPERTY GUNMOD_EXTENSION_DEFERRED TRUE)
    cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _gunmod_attach_extension_targets)
endif()
