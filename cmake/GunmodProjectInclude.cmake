# Gunmod extension build contract.
#
# Attach Gunmod-owned translation units to the already-created Featureful
# targets. The authoritative weapon implementations are server-only; the
# client receives metadata-only registry mirrors for HUD/model lookups.

set_property(GLOBAL PROPERTY GUNMOD_EXTENSION_ROOT
    "${CMAKE_CURRENT_LIST_DIR}/../port/gunmod")

function(_gunmod_attach_extension_targets)
    get_property(_gunmod_root GLOBAL PROPERTY GUNMOD_EXTENSION_ROOT)
    if(NOT IS_DIRECTORY "${_gunmod_root}")
        message(FATAL_ERROR "Gunmod extension root does not exist: ${_gunmod_root}")
    endif()

    # Authoritative Gunmod weapon behavior and world entities stay server-side.
    set(_gunmod_server_sources
        "${_gunmod_root}/ar2.cpp"
        "${_gunmod_root}/big_cock.cpp"
        "${_gunmod_root}/gunmod_rules.cpp"
        "${_gunmod_root}/prop.cpp"
        "${_gunmod_root}/gravgun.cpp"
        "${_gunmod_root}/ar2ball.cpp"
        "${_gunmod_root}/ar2_ammo.cpp"
        "${_gunmod_root}/ar2_server.cpp"
        "${_gunmod_root}/big_cock_ammo.cpp"
        "${_gunmod_root}/flying_crowbar.cpp"
        "${_gunmod_root}/bottle.cpp"
        "${_gunmod_root}/gmgrenade.cpp"
    )

    # Client code only registers weapon IDs and the metadata needed by HUD,
    # viewmodel and generic weapon lookups. No custom attack logic is linked.
    set(_gunmod_client_sources
        "${_gunmod_root}/gunmod_client_weapons.cpp"
    )

    foreach(_source IN LISTS _gunmod_server_sources _gunmod_client_sources)
        if(NOT EXISTS "${_source}")
            message(FATAL_ERROR "Gunmod source listed for build is missing: ${_source}")
        endif()
    endforeach()

    if(NOT TARGET server)
        message(FATAL_ERROR "Featureful server target missing before Gunmod injection.")
    endif()
    if(NOT TARGET client)
        message(FATAL_ERROR "Featureful client target missing before Gunmod injection.")
    endif()

    target_sources(server PRIVATE ${_gunmod_server_sources})
    target_include_directories(server PRIVATE
        "${_gunmod_root}" "${CMAKE_SOURCE_DIR}/dlls"
        "${CMAKE_SOURCE_DIR}/dlls/wpn_shared" "${CMAKE_SOURCE_DIR}/common"
        "${CMAKE_SOURCE_DIR}/engine" "${CMAKE_SOURCE_DIR}/pm_shared"
        "${CMAKE_SOURCE_DIR}/game_shared" "${CMAKE_SOURCE_DIR}/public")
    target_compile_definitions(server PRIVATE
        GUNMOD_EXTENSION_BUILD=1 GUNMOD_EXTENSION_SERVER=1)

    target_sources(client PRIVATE ${_gunmod_client_sources})
    target_include_directories(client PRIVATE
        "${_gunmod_root}" "${CMAKE_SOURCE_DIR}/cl_dll"
        "${CMAKE_SOURCE_DIR}/dlls" "${CMAKE_SOURCE_DIR}/dlls/wpn_shared"
        "${CMAKE_SOURCE_DIR}/common" "${CMAKE_SOURCE_DIR}/engine"
        "${CMAKE_SOURCE_DIR}/pm_shared" "${CMAKE_SOURCE_DIR}/game_shared"
        "${CMAKE_SOURCE_DIR}/public")
    target_compile_definitions(client PRIVATE
        GUNMOD_EXTENSION_BUILD=1 GUNMOD_EXTENSION_CLIENT=1)

    message(STATUS "Gunmod server sources: ${_gunmod_server_sources}")
    message(STATUS "Gunmod client sources: ${_gunmod_client_sources}")
endfunction()

get_property(_gunmod_deferred GLOBAL PROPERTY GUNMOD_EXTENSION_DEFERRED)
if(NOT _gunmod_deferred)
    set_property(GLOBAL PROPERTY GUNMOD_EXTENSION_DEFERRED TRUE)
    cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _gunmod_attach_extension_targets)
endif()
