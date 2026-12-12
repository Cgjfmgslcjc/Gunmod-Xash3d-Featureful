# Gunmod extension build contract.
#
# This file is injected with CMAKE_PROJECT_INCLUDE. It attaches only
# Gunmod-owned translation units to the already-created Featureful targets.
# The upstream Featureful SDK tree is never edited.
#
# Source ownership:
#   shared: weapon classes whose metadata and LINK_WEAPON registrations must
#           exist in both DLLs
#   server: authoritative entities, ammo pickups, rules and world logic
#   client: client-only presentation/input extensions
#
# Keep this file as the single source-of-truth for the extension boundary.

set_property(GLOBAL PROPERTY GUNMOD_EXTENSION_ROOT
    "${CMAKE_CURRENT_LIST_DIR}/../port/gunmod")

function(_gunmod_attach_extension_targets)
    get_property(_gunmod_root GLOBAL PROPERTY GUNMOD_EXTENSION_ROOT)

    if(NOT IS_DIRECTORY "${_gunmod_root}")
        message(FATAL_ERROR "Gunmod extension root does not exist: ${_gunmod_root}")
    endif()

    # Each Gunmod weapon class is registered by LINK_WEAPON_TO_CLASS. That
    # static WeaponRegistrator runs in both DLLs and writes the extension's
    # explicit ID slot into Featureful's existing runtime WeaponInfo table.
    # These IDs are extension-owned (32-35); native Featureful IDs are untouched.
    set(_gunmod_shared_sources
        "${_gunmod_root}/ar2.cpp"
        "${_gunmod_root}/big_cock.cpp"
        "${_gunmod_root}/gravgun.cpp"
        "${_gunmod_root}/gateofbabylon.cpp"
    )

    set(_gunmod_server_sources
        "${_gunmod_root}/gunmod_rules.cpp"
        "${_gunmod_root}/prop.cpp"
        "${_gunmod_root}/ar2ball.cpp"
        "${_gunmod_root}/ar2_ammo.cpp"
        "${_gunmod_root}/ar2_server.cpp"
        "${_gunmod_root}/big_cock_ammo.cpp"
        "${_gunmod_root}/flying_crowbar.cpp"
        "${_gunmod_root}/bottle.cpp"
        "${_gunmod_root}/gmgrenade.cpp"
    )

    # Client-only files are added here when an extension genuinely needs
    # custom rendering or input. Do not compile server entity implementations
    # into the client merely to share weapon metadata.
    set(_gunmod_client_sources)

    foreach(_source IN LISTS _gunmod_shared_sources _gunmod_server_sources _gunmod_client_sources)
        if(NOT EXISTS "${_source}")
            message(FATAL_ERROR "Gunmod source listed for build is missing: ${_source}")
        endif()
    endforeach()

    if(NOT TARGET server)
        message(FATAL_ERROR
            "Featureful server target was not created before Gunmod injection. "
            "Refusing to produce a silently incomplete game DLL.")
    endif()
    if(NOT TARGET client)
        message(FATAL_ERROR
            "Featureful client target was not created before Gunmod injection. "
            "Refusing to produce an APK without the Gunmod client weapon registry.")
    endif()

    target_sources(server PRIVATE
        ${_gunmod_shared_sources}
        ${_gunmod_server_sources}
    )
    target_include_directories(server PRIVATE
        "${_gunmod_root}"
        "${CMAKE_SOURCE_DIR}/dlls"
        "${CMAKE_SOURCE_DIR}/dlls/wpn_shared"
        "${CMAKE_SOURCE_DIR}/common"
        "${CMAKE_SOURCE_DIR}/engine"
        "${CMAKE_SOURCE_DIR}/pm_shared"
        "${CMAKE_SOURCE_DIR}/game_shared"
        "${CMAKE_SOURCE_DIR}/public"
    )
    target_compile_definitions(server PRIVATE
        GUNMOD_EXTENSION_BUILD=1
        GUNMOD_EXTENSION_SERVER=1
    )

    target_sources(client PRIVATE
        ${_gunmod_shared_sources}
        ${_gunmod_client_sources}
    )
    target_include_directories(client PRIVATE
        "${_gunmod_root}"
        "${CMAKE_SOURCE_DIR}/cl_dll"
        "${CMAKE_SOURCE_DIR}/dlls"
        "${CMAKE_SOURCE_DIR}/dlls/wpn_shared"
        "${CMAKE_SOURCE_DIR}/common"
        "${CMAKE_SOURCE_DIR}/engine"
        "${CMAKE_SOURCE_DIR}/pm_shared"
        "${CMAKE_SOURCE_DIR}/game_shared"
        "${CMAKE_SOURCE_DIR}/public"
    )
    target_compile_definitions(client PRIVATE
        GUNMOD_EXTENSION_BUILD=1
        GUNMOD_EXTENSION_CLIENT=1
    )

    message(STATUS "Gunmod extension attached: server shared=${_gunmod_shared_sources}; server-only=${_gunmod_server_sources}")
    message(STATUS "Gunmod extension attached: client shared=${_gunmod_shared_sources}; client-only=${_gunmod_client_sources}")
endfunction()

get_property(_gunmod_deferred GLOBAL PROPERTY GUNMOD_EXTENSION_DEFERRED)
if(NOT _gunmod_deferred)
    set_property(GLOBAL PROPERTY GUNMOD_EXTENSION_DEFERRED TRUE)
    cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _gunmod_attach_extension_targets)
endif()
