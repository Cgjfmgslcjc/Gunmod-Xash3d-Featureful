# Gunmod server-only extension build contract.
#
# The Featureful client target is deliberately left untouched. Every Gunmod
# translation unit is attached only to the authoritative server target so
# libclient remains the byte-for-byte SDK client build for the selected ABI.

set_property(GLOBAL PROPERTY GUNMOD_EXTENSION_ROOT
    "${CMAKE_CURRENT_LIST_DIR}/../port/gunmod")

function(_gunmod_attach_extension_targets)
    get_property(_gunmod_root GLOBAL PROPERTY GUNMOD_EXTENSION_ROOT)
    if(NOT IS_DIRECTORY "${_gunmod_root}")
        message(FATAL_ERROR "Gunmod extension root does not exist: ${_gunmod_root}")
    endif()

    # Kept as an explicit empty set so the source-boundary audit can verify
    # that no Gunmod translation unit is assigned to the client.
    set(_gunmod_client_sources)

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
        "${_gunmod_root}/gateofbabylon.cpp"
        "${_gunmod_root}/portalgun.cpp"
    )

    foreach(_source IN LISTS _gunmod_server_sources)
        if(NOT EXISTS "${_source}")
            message(FATAL_ERROR "Gunmod server source listed for build is missing: ${_source}")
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

    # No target_sources(), include directories or compile definitions are
    # added to client. Featureful's original client sources remain untouched.
    message(STATUS "Gunmod server-only sources: ${_gunmod_server_sources}")
    message(STATUS "Featureful client target: unchanged")
endfunction()

get_property(_gunmod_deferred GLOBAL PROPERTY GUNMOD_EXTENSION_DEFERRED)
if(NOT _gunmod_deferred)
    set_property(GLOBAL PROPERTY GUNMOD_EXTENSION_DEFERRED TRUE)
    cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _gunmod_attach_extension_targets)
endif()
