# Gunmod extension build contract.
# Gameplay remains server-authoritative; weapon metadata and shared prediction are also compiled for the client.

set_property(GLOBAL PROPERTY GUNMOD_EXTENSION_ROOT
    "${CMAKE_CURRENT_LIST_DIR}/../port/gunmod")

function(_gunmod_attach_extension_targets)
    get_property(_gunmod_root GLOBAL PROPERTY GUNMOD_EXTENSION_ROOT)
    if(NOT IS_DIRECTORY "${_gunmod_root}")
        message(FATAL_ERROR "Gunmod extension root does not exist: ${_gunmod_root}")
    endif()

    # Lua is embedded into the server game library. Pin the upstream source
    # archive and checksum so every Android ABI builds the same interpreter.
    include(FetchContent)
    FetchContent_Declare(gunmod_lua_source
        URL https://www.lua.org/ftp/lua-5.4.9.tar.gz
        URL_HASH SHA256=2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6
    )
    FetchContent_GetProperties(gunmod_lua_source)
    if(NOT gunmod_lua_source_POPULATED)
        FetchContent_Populate(gunmod_lua_source)
    endif()

    if(NOT TARGET gunmod_lua)
        set(_gunmod_lua_src "${gunmod_lua_source_SOURCE_DIR}/src")
        add_library(gunmod_lua STATIC
            "${_gunmod_lua_src}/lapi.c"
            "${_gunmod_lua_src}/lauxlib.c"
            "${_gunmod_lua_src}/lbaselib.c"
            "${_gunmod_lua_src}/lcode.c"
            "${_gunmod_lua_src}/lcorolib.c"
            "${_gunmod_lua_src}/lctype.c"
            "${_gunmod_lua_src}/ldblib.c"
            "${_gunmod_lua_src}/ldebug.c"
            "${_gunmod_lua_src}/ldo.c"
            "${_gunmod_lua_src}/ldump.c"
            "${_gunmod_lua_src}/lfunc.c"
            "${_gunmod_lua_src}/lgc.c"
            "${_gunmod_lua_src}/linit.c"
            "${_gunmod_lua_src}/liolib.c"
            "${_gunmod_lua_src}/llex.c"
            "${_gunmod_lua_src}/lmathlib.c"
            "${_gunmod_lua_src}/lmem.c"
            "${_gunmod_lua_src}/loadlib.c"
            "${_gunmod_lua_src}/lobject.c"
            "${_gunmod_lua_src}/lopcodes.c"
            "${_gunmod_lua_src}/loslib.c"
            "${_gunmod_lua_src}/lparser.c"
            "${_gunmod_lua_src}/lstate.c"
            "${_gunmod_lua_src}/lstring.c"
            "${_gunmod_lua_src}/lstrlib.c"
            "${_gunmod_lua_src}/ltable.c"
            "${_gunmod_lua_src}/ltablib.c"
            "${_gunmod_lua_src}/ltm.c"
            "${_gunmod_lua_src}/lundump.c"
            "${_gunmod_lua_src}/lutf8lib.c"
            "${_gunmod_lua_src}/lvm.c"
            "${_gunmod_lua_src}/lzio.c"
        )
        target_include_directories(gunmod_lua PUBLIC "${_gunmod_lua_src}")
        set_target_properties(gunmod_lua PROPERTIES
            POSITION_INDEPENDENT_CODE ON
            C_STANDARD 99
            C_STANDARD_REQUIRED ON
        )
    endif()

    set(_gunmod_client_sources
        "${_gunmod_root}/gunmod_client_weapons.cpp"
        "${_gunmod_root}/jumpkit_shared.cpp"
    )

    set(_gunmod_server_sources
        "${_gunmod_root}/ar2.cpp"
        "${_gunmod_root}/big_cock.cpp"
        "${_gunmod_root}/gunmod_rules.cpp"
        "${_gunmod_root}/gunmod_entity_registry.cpp"
        "${_gunmod_root}/gunmod_script_entity.cpp"
        "${_gunmod_root}/gunmod_lua_runtime.cpp"
        "${_gunmod_root}/coop.cpp"
        "${_gunmod_root}/coop_checkpoint_state.cpp"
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
        "${_gunmod_root}/jumpkit.cpp"
        "${_gunmod_root}/bot_drop_memory.cpp"
        "${_gunmod_root}/bot_cliff_behavior.cpp"
        "${_gunmod_root}/bot_panic_fall.cpp"
        "${_gunmod_root}/bot_chat_lines.cpp"
        "${_gunmod_root}/bot_chat_interaction.cpp"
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
    target_link_libraries(server PRIVATE gunmod_lua)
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
    message(STATUS "Gunmod server sources: ${_gunmod_server_sources}")
    message(STATUS "Gunmod client metadata/shared-prediction sources: ${_gunmod_client_sources}")
endfunction()

get_property(_gunmod_deferred GLOBAL PROPERTY GUNMOD_EXTENSION_DEFERRED)
if(NOT _gunmod_deferred)
    set_property(GLOBAL PROPERTY GUNMOD_EXTENSION_DEFERRED TRUE)
    cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _gunmod_attach_extension_targets)
endif()
