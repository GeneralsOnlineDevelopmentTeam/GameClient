# Generals Online part of GeneralsMD/Code/Main/CMakeLists.txt, included right after add_executable(z_generals).

rts_copy_modern_media_files(z_generals)
rts_add_license_files(z_generals)

include(${CMAKE_CURRENT_LIST_DIR}/version-info.cmake)
genonline_version_info(z_generals zerohour "Generals Online client for Zero Hour")

macro(genonline_zerohour_main_targets)
    set_target_properties(z_generals PROPERTIES OUTPUT_NAME "genonline_zerohour${RTS_BUILD_OUTPUT_SUFFIX}")
    if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)
        # The 32 bit game gets 4 GB of address space on 64 bit Windows instead of 2 GB.
        target_link_options(z_generals PRIVATE /LARGEADDRESSAWARE)
    endif()

    if(WIN32)
        # The bundled discord-rpc.dll is 32-bit. A 64-bit game fails to load it and runs without Rich Presence.
        if(CMAKE_SIZEOF_VOID_P EQUAL 4)
            add_custom_command(TARGET z_generals POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_SOURCE_DIR}/Core/GameEngine/Source/GameNetwork/GenOnline/Vendor/DiscordRPC/discord-rpc.dll"
                    "$<TARGET_FILE_DIR:z_generals>/discord-rpc.dll"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_SOURCE_DIR}/Core/GameEngine/Source/GameNetwork/GenOnline/Vendor/DiscordRPC/LICENSE.txt"
                    "$<TARGET_FILE_DIR:z_generals>/discord-rpc-LICENSE.txt"
            )
        endif()
    endif()

    genonline_crash_daemon(zerohour_crash_daemon)
    if(zerohour_crash_daemon)
        # sentry's native backend runs its crash daemon as a separate process next to the game.
        # The daemon is renamed to CrashReportHandler because EAC lets a process whose name starts with CrashReport
        # read the game after a crash. The crash report adapters pass this name to sentry.
        add_custom_command(TARGET z_generals POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${zerohour_crash_daemon}"
                "$<TARGET_FILE_DIR:z_generals>/CrashReportHandler${CMAKE_EXECUTABLE_SUFFIX}"
        )
    endif()

    if(TARGET SDL3::SDL3-shared)
        # The client folder runs from wherever the launcher installs it, so the game finds SDL3 next to itself.
        if(WIN32)
            set(sdl3_runtime_name "$<TARGET_FILE_NAME:SDL3::SDL3-shared>")
        else()
            set(sdl3_runtime_name "$<TARGET_SONAME_FILE_NAME:SDL3::SDL3-shared>")
            if(APPLE)
                set_target_properties(z_generals PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "@executable_path")
            else()
                set_target_properties(z_generals PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
            endif()
        endif()
        add_custom_command(TARGET z_generals POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:SDL3::SDL3-shared>"
                "$<TARGET_FILE_DIR:z_generals>/${sdl3_runtime_name}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${sdl3_SOURCE_DIR}/LICENSE.txt"
                "$<TARGET_FILE_DIR:z_generals>/SDL3-LICENSE.txt"
        )
    endif()
endmacro()

macro(genonline_zerohour_install)
    if(RTS_INSTALL_PREFIX_ZEROHOUR)
        rts_install_license_files(z_generals "${RTS_INSTALL_PREFIX_ZEROHOUR}")
        genonline_crash_daemon(zerohour_crash_daemon)
        if(zerohour_crash_daemon)
            # sentry's native backend needs its crash daemon next to the game, see the post build step above.
            install(PROGRAMS "${zerohour_crash_daemon}"
                DESTINATION "${RTS_INSTALL_PREFIX_ZEROHOUR}" RENAME "CrashReportHandler${CMAKE_EXECUTABLE_SUFFIX}")
        endif()
        if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
            # discord-rpc.dll is copied next to the build output by the post build step above.
            set(DISCORD_RPC_DIR "${CMAKE_SOURCE_DIR}/Core/GameEngine/Source/GameNetwork/GenOnline/Vendor/DiscordRPC")
            install(FILES "${DISCORD_RPC_DIR}/discord-rpc.dll" DESTINATION "${RTS_INSTALL_PREFIX_ZEROHOUR}")
            install(FILES "${DISCORD_RPC_DIR}/LICENSE.txt" DESTINATION "${RTS_INSTALL_PREFIX_ZEROHOUR}" RENAME discord-rpc-LICENSE.txt)
        endif()
    endif()
endmacro()

cmake_language(DEFER CALL genonline_zerohour_main_targets)
# The install rules need the install path that GeneralsMD/CMakeLists.txt reads after this directory.
cmake_language(DEFER DIRECTORY ${CMAKE_SOURCE_DIR}/GeneralsMD CALL genonline_zerohour_install)
