# Gunmod extension overlay.
#
# Loaded by CMAKE_PROJECT_INCLUDE from the Android build invocation. The
# deferred callback runs after Featureful has created its native targets.
# No file under upstream/halflife-featureful is patched or rewritten.

set(GUNMOD_EXTENSION_ROOT "${CMAKE_CURRENT_LIST_DIR}/../port/gunmod")

function(_gunmod_attach_extension_targets)
    set(_gunmod_common_sources
        "${GUNMOD_EXTENSION_ROOT}/gunmod_rules.cpp"
        "${GUNMOD_EXTENSION_ROOT}/prop.cpp"
        "${GUNMOD_EXTENSION_ROOT}/gravgun.cpp"
        "${GUNMOD_EXTENSION_ROOT}/ar2ball.cpp"
        "${GUNMOD_EXTENSION_ROOT}/ar2.cpp"
        "${GUNMOD_EXTENSION_ROOT}/big_cock.cpp"
        "${GUNMOD_EXTENSION_ROOT}/flying_crowbar.cpp"
        "${GUNMOD_EXTENSION_ROOT}/bottle.cpp"
        "${GUNMOD_EXTENSION_ROOT}/gateofbabylon.cpp"
        "${GUNMOD_EXTENSION_ROOT}/gmgrenade.cpp"
    )

    if(TARGET server)
        target_sources(server PRIVATE ${_gunmod_common_sources})
        target_include_directories(server PRIVATE
            "${GUNMOD_EXTENSION_ROOT}"
            "${CMAKE_SOURCE_DIR}/dlls"
            "${CMAKE_SOURCE_DIR}/dlls/wpn_shared"
            "${CMAKE_SOURCE_DIR}/common"
            "${CMAKE_SOURCE_DIR}/engine"
            "${CMAKE_SOURCE_DIR}/pm_shared"
            "${CMAKE_SOURCE_DIR}/game_shared"
            "${CMAKE_SOURCE_DIR}/public"
        )
        target_compile_definitions(server PRIVATE GUNMOD_EXTENSION_BUILD=1)
    endif()

    if(TARGET client)
        target_sources(client PRIVATE "${GUNMOD_EXTENSION_ROOT}/big_cock.cpp")
        target_include_directories(client PRIVATE
            "${GUNMOD_EXTENSION_ROOT}"
            "${CMAKE_SOURCE_DIR}/cl_dll"
            "${CMAKE_SOURCE_DIR}/dlls"
            "${CMAKE_SOURCE_DIR}/dlls/wpn_shared"
            "${CMAKE_SOURCE_DIR}/common"
            "${CMAKE_SOURCE_DIR}/engine"
            "${CMAKE_SOURCE_DIR}/pm_shared"
            "${CMAKE_SOURCE_DIR}/game_shared"
            "${CMAKE_SOURCE_DIR}/public"
        )
        target_compile_definitions(client PRIVATE GUNMOD_EXTENSION_BUILD=1)
    endif()
endfunction()

cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _gunmod_attach_extension_targets)
