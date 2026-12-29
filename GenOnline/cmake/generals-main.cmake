# Generals Online part of Generals/Code/Main/CMakeLists.txt, included right after add_executable(g_generals).

rts_copy_modern_media_files(g_generals)
rts_add_license_files(g_generals)

include(${CMAKE_CURRENT_LIST_DIR}/version-info.cmake)
genonline_version_info(g_generals generals "Generals Online client for Generals")

macro(genonline_generals_main_targets)
    set_target_properties(g_generals PROPERTIES OUTPUT_NAME "genonline_generals${RTS_BUILD_OUTPUT_SUFFIX}")
    if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)
        # The 32 bit game gets 4 GB of address space on 64 bit Windows instead of 2 GB.
        target_link_options(g_generals PRIVATE /LARGEADDRESSAWARE)
    endif()

    if(WIN32)
        # The bundled discord-rpc.dll is 32-bit. A 64-bit game fails to load it and runs without Rich Presence.
        if(CMAKE_SIZEOF_VOID_P EQUAL 4)
            add_custom_command(TARGET g_generals POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_SOURCE_DIR}/Core/GameEngine/Source/GameNetwork/GenOnline/Vendor/DiscordRPC/discord-rpc.dll"
                    "$<TARGET_FILE_DIR:g_generals>/discord-rpc.dll"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_SOURCE_DIR}/Core/GameEngine/Source/GameNetwork/GenOnline/Vendor/DiscordRPC/LICENSE.txt"
                    "$<TARGET_FILE_DIR:g_generals>/discord-rpc-LICENSE.txt"
            )
        endif()
    endif()

    genonline_crash_daemon(generals_crash_daemon)
    if(generals_crash_daemon)
        # Sentry's crash daemon runs beside the game as CrashReportHandler, the name the crash report adapters pass to sentry.
        add_custom_command(TARGET g_generals POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${generals_crash_daemon}"
                "$<TARGET_FILE_DIR:g_generals>/CrashReportHandler${CMAKE_EXECUTABLE_SUFFIX}"
        )
    endif()
endmacro()

macro(genonline_generals_install)
    if(RTS_INSTALL_PREFIX_GENERALS)
        rts_install_license_files(g_generals "${RTS_INSTALL_PREFIX_GENERALS}")
        genonline_crash_daemon(generals_crash_daemon)
        if(generals_crash_daemon)
            # sentry's native backend needs its crash daemon next to the game, see the post build step above.
            install(PROGRAMS "${generals_crash_daemon}"
                DESTINATION "${RTS_INSTALL_PREFIX_GENERALS}" RENAME "CrashReportHandler${CMAKE_EXECUTABLE_SUFFIX}")
        endif()
        if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
            # discord-rpc.dll is copied next to the build output by the post build step above.
            set(DISCORD_RPC_DIR "${CMAKE_SOURCE_DIR}/Core/GameEngine/Source/GameNetwork/GenOnline/Vendor/DiscordRPC")
            install(FILES "${DISCORD_RPC_DIR}/discord-rpc.dll" DESTINATION "${RTS_INSTALL_PREFIX_GENERALS}")
            install(FILES "${DISCORD_RPC_DIR}/LICENSE.txt" DESTINATION "${RTS_INSTALL_PREFIX_GENERALS}" RENAME discord-rpc-LICENSE.txt)
        endif()
    endif()
endmacro()

cmake_language(DEFER CALL genonline_generals_main_targets)
# The install rules need the install path that Generals/CMakeLists.txt reads after this directory.
cmake_language(DEFER DIRECTORY ${CMAKE_SOURCE_DIR}/Generals CALL genonline_generals_install)
