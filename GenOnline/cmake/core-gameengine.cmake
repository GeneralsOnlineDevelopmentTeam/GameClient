# Generals Online part of Core/GameEngine/CMakeLists.txt, included after its source list.

list(REMOVE_ITEM GAMEENGINE_SRC
    Include/GameNetwork/GameSpy/PeerThread.h
    Source/GameNetwork/GameSpy/GSConfig.cpp
    Source/GameNetwork/GameSpy/LadderDefs.cpp
    Source/GameNetwork/GameSpy/PeerDefs.cpp
    Source/GameNetwork/GameSpy/Thread/BuddyThread.cpp
    Source/GameNetwork/GameSpy/Thread/GameResultsThread.cpp
    Source/GameNetwork/GameSpy/Thread/PeerThread.cpp
    Source/GameNetwork/GameSpy/Thread/PersistentStorageThread.cpp
)

list(APPEND GAMEENGINE_SRC
    Include/Common/AdaptiveQuality.h
    Include/Common/AdaptiveQualityModel.h
    Include/Common/ExceptionDetails.h
    Include/Common/AdaptiveQualityPower.h
    Include/Common/GenOnlineStaticDetailLevel.h
    Include/Common/GOUIColors.h
    Include/Common/StatsExporter.h
    Include/Common/MatchEvents.h
    Include/Common/LocalApiControl.h
    Include/Common/LocalApiLive.h
    Include/Common/LocalApiLobby.h
    Include/Common/LocalApiReaders.h
    Include/Common/LocalApiQuery.h
    Include/Common/StatsUploader.h
    Include/GameClient/GenOnlineAssetWarmer.h
    Include/GameClient/GenOnlineInGamePanel.h
    Include/GameClient/GenOnlineChatWrap.h
    Include/GameClient/GenOnlineContextMenu.h
    Include/GameClient/GenOnlineTextEntryEdit.h
    Include/GameClient/GenOnlineUIKit.h
    Include/GameClient/GenOnlineLobbyRoom.h
    Include/GameClient/GenOnlineLobbyDock.h
    Include/GameClient/GenOnlineLobbyDockMenu.h
    Include/GameClient/GenOnlineLanLobby.h
    Include/GameClient/GenOnlineListView.h
    Include/GameClient/GenOnlineStartingCash.h
    Include/GameClient/GenOnlineLobbyFilterMenu.h
    Include/GameNetwork/GenOnline/GenOnlineStatsRequests.h
    Include/GameNetwork/GenOnline/GenOnlineMapSuggestionLimit.h
    Include/GameNetwork/GenOnline/GenOnlinePlayableArea.h
    Source/GameNetwork/GenOnline/GenOnlinePlayableArea.cpp
    Include/GameClient/GenOnlineMenus.h
    Include/GameClient/GenOnlineMiniProfile.h
    Include/GameClient/GenOnlineMotd.h
    Include/GameClient/GenOnlineMotdImages.h
    Include/GameClient/GenOnlineRankProgress.h
    Include/GameClient/GenOnlineMyReportsDialog.h
    Include/GameClient/GenOnlineSanctionDialog.h
    Include/GameClient/GenOnlineFeedbackDialog.h
    Include/GameNetwork/GenOnline/GenOnlineFeedback.h
    Include/GameClient/GenOnlineScoreScreenActions.h
    Include/GameClient/GenOnlineUserSection.h
    Include/GameClient/GenOnlineWhisper.h
    Include/GameClient/GUI/ChatCompletion.h
    Include/GameClient/GUI/ChatCompletionSets.h
    Include/GameClient/GUI/ChatMentions.h
    Include/GameClient/MapCacheJson.h
    Include/GameLogic/Pathfinder/PathfindOpenHeap.h
    Include/GameLogic/Pathfinder/PathfindZoneRelabel.h
    Include/GameClient/MapPreviewIcons.h
    Include/GameClient/MapSelectList.h
    Include/GameNetwork/ConnectionStats.h
    Include/GameNetwork/Online/GameSpy/GameSpyMatchmaking.h
    Include/GameNetwork/Online/GameSpy/GameSpyGameHooks.h
    Include/GameNetwork/Online/GameSpy/GameSpyProviderFactory.h
    Include/GameNetwork/Online/GameSpy/GameSpySession.h
    Include/GameNetwork/Online/IOnlineChat.h
    Include/GameNetwork/Online/IOnlineConfig.h
    Include/GameNetwork/Online/IOnlineGameHooks.h
    Include/GameNetwork/Online/IOnlineLadder.h
    Include/GameNetwork/Online/IOnlineLobbyState.h
    Include/GameNetwork/Online/IOnlineMatchmaking.h
    Include/GameNetwork/Online/IOnlinePresence.h
    Include/GameNetwork/Online/IOnlineResults.h
    Include/GameNetwork/Online/IOnlineSession.h
    Include/GameNetwork/Online/IOnlineStats.h
    Include/GameNetwork/Online/OnlineProviderFactory.h
    Include/GameNetwork/Online/OnlineProviderType.h
    Include/GameNetwork/Online/OnlineRpcTypes.h
    Include/GameNetwork/TransportFactory.h
    Include/GameNetwork/UDPTransport.h
    Source/Common/AdaptiveQuality.cpp
    Source/Common/ExceptionDetails.cpp
    Source/Common/GOUIColors.cpp
    Source/Common/StatsExporter.cpp
    Source/Common/MatchEvents.cpp
    Source/Common/LocalApiControl.cpp
    Source/Common/LocalApiLive.cpp
    Source/Common/LocalApiLobby.cpp
    Source/Common/LocalApiReaders.cpp
    Source/Common/LocalApiQuery.cpp
    Source/Common/StatsUploader.cpp
    Source/GameClient/GUI/ChatCompletion.cpp
    Source/GameClient/GUI/ChatCompletionSets.cpp
    Source/GameClient/GUI/ChatMentions.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineBuddyOverlay.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineInGamePanel.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineChatWrap.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineCommunicator.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineGameSetupMenu.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineContextMenu.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineMotd.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineMotdImages.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineRankProgress.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineTextEntryEdit.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineUIKit.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineLobbyMenu.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineLobbyDockMenu.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineLanLobby.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineListView.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineStartingCash.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineLobbyFilterMenu.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineLoginMenu.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineSignInDialog.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineUserSection.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineMapSelectMenu.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineMiniProfile.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineMyReportsDialog.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineSanctionDialog.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineFeedbackDialog.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineScoreScreenActions.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineOptionsMenu.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlinePlayerInfoOverlay.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlinePopupHostGame.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlinePopupJoinGame.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineQuickMatchMenu.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineWelcomeMenu.cpp
    Source/GameClient/GUI/GUICallbacks/Menus/GenOnline/GenOnlineWhisper.cpp
    Source/GameClient/GUI/MapSelectList.cpp
    Source/GameClient/MapCacheJson.cpp
    Source/GameClient/MapPreviewIcons.cpp
    Source/GameClient/GenOnlineAssetWarmer.cpp
    Source/GameNetwork/ConnectionStats.cpp
    Source/GameNetwork/Online/GameSpy/BuddyThread.cpp
    Source/GameNetwork/Online/GameSpy/GSConfig.cpp
    Source/GameNetwork/Online/GameSpy/GameResultsThread.cpp
    Source/GameNetwork/Online/GameSpy/GameSpyGameHooks.cpp
    Source/GameNetwork/Online/GameSpy/GameSpyMatchmaking.cpp
    Source/GameNetwork/Online/GameSpy/GameSpyProviderFactory.cpp
    Source/GameNetwork/Online/GameSpy/GameSpySession.cpp
    Source/GameNetwork/Online/GameSpy/LadderDefs.cpp
    Source/GameNetwork/Online/GameSpy/PeerDefs.cpp
    Source/GameNetwork/Online/GameSpy/PeerThread.cpp
    Source/GameNetwork/Online/GameSpy/PersistentStorageThread.cpp
    Source/GameNetwork/Online/OnlineProviderFactory.cpp
    Include/GameNetwork/PeerTransport/PeerTransport.h
    Include/GameNetwork/PeerTransport/GnsNetworkConfig.h
    Include/GameNetwork/PeerTransport/GnsPeerNetwork.h
    Include/GameNetwork/PeerTransport/GnsPeerTransport.h
    Include/GameNetwork/PeerTransport/PeerRouteLabel.h
    Include/GameNetwork/PeerTransport/PeerSignalChannel.h
    Include/GameNetwork/PeerTransport/PluginPeerTransport.h
    Source/GameNetwork/PeerTransport/GnsPeerNetwork.cpp
    Source/GameNetwork/PeerTransport/GnsPeerTransport.cpp
    Source/GameNetwork/PeerTransport/PeerRouteLabel.cpp
    Source/GameNetwork/PeerTransport/PeerSignalChannel.cpp
    Source/GameNetwork/PeerTransport/PeerTransportLog.cpp
    Source/GameNetwork/PeerTransport/PluginPeerTransport.cpp
    Source/GameNetwork/TransportFactory.cpp
    Source/GameNetwork/UDPTransport.cpp
    Include/GameNetwork/GenOnline/json.hpp
    Include/GameNetwork/GenOnline/DiscordRichPresence.h
    Include/GameNetwork/GenOnline/Vendor/DiscordRPC/discord_rpc.h
    Include/GameNetwork/GenOnline/ConnectionRating.h
    Include/GameNetwork/GenOnline/LinkHealth.h
    Include/GameNetwork/GenOnline/MatchKeys.h
    Include/GameNetwork/GenOnline/GenOnlinePermissionTicket.h
    Include/GameNetwork/GenOnline/GenOnlinePermissionTicketKeys.h
    Include/GameNetwork/GenOnline/NetworkMesh.h
    Include/GameNetwork/GenOnline/NetBytes.h
    Include/GameNetwork/GenOnline/PacketFeedback.h
    Include/GameNetwork/GenOnline/GenOnlineDefines.h
    Include/GameNetwork/GenOnline/GenOnlineGame.h
    Include/GameNetwork/GenOnline/GenOnlineInclude.h
    Include/GameNetwork/GenOnline/GenOnlineInterfaces.h
    Include/GameNetwork/GenOnline/GenOnlineTypes.h
    Include/GameNetwork/GenOnline/GenOnlineAnticheatKind.h
    Include/GameNetwork/GenOnline/GenOnlineAuth.h
    Include/GameNetwork/GenOnline/GenOnlineReleaseBuild.h
    Include/GameNetwork/GenOnline/GenOnlineReplayGenerations.h
    Include/GameNetwork/GenOnline/GenOnlineInit.h
    Include/GameNetwork/GenOnline/GenOnlineCRuntimeFailureHandlers.h
    Include/GameNetwork/GenOnline/GenOnlineCrashReports.h
    Include/GameNetwork/GenOnline/GenOnlineCrashReportsSentry.h
    Include/GameNetwork/GenOnline/GenOnlineCharacterLocale.h
    Include/GameNetwork/GenOnline/GenOnlineLobbyInterface.h
    Include/GameNetwork/GenOnline/GenOnlineMainMenuUtils.h
    Include/GameNetwork/GenOnline/GenOnlineChatFilter.h
    Include/GameNetwork/GenOnline/GenOnlineChatFilterList.h
    Include/GameNetwork/GenOnline/GenOnlineOptionValues.h
    Include/GameNetwork/GenOnline/GenOnlineContentTables.h
    Include/GameNetwork/GenOnline/GenOnlineRegionPing.h
    Include/GameNetwork/GenOnline/GenOnlineModeration.h
    Include/GameNetwork/GenOnline/GenOnlineRoomsInterface.h
    Include/GameNetwork/GenOnline/GenOnlineStatsInterface.h
    Include/GameNetwork/GenOnline/GenOnlineSocialInterface.h
    Include/GameNetwork/GenOnline/GenOnlineMatchmakingInterface.h
    Include/GameNetwork/GenOnline/GenOnlineBotRunner.h
    Include/GameNetwork/GenOnline/GenOnlineRelaunch.h
    Include/GameNetwork/GenOnline/GenOnlineClientDescription.h
    Include/GameNetwork/GenOnline/GenOnlineClientFile.h
    Include/GameNetwork/GenOnline/GenOnlineGameFolder.h
    Include/GameNetwork/GenOnline/GenOnlineMapArchive.h
    Include/GameNetwork/GenOnline/GenOnlineCrashReport.h
    Include/GameNetwork/GenOnline/GenOnlinePluginRoles.h
    Include/GameNetwork/GenOnline/GenOnlineRenderBackend.h
    Include/GameNetwork/GenOnline/GenOnlineSettings.h
    Include/GameNetwork/GenOnline/HTTP/HTTPManager.h
    Include/GameNetwork/GenOnline/HTTP/HTTPRequest.h
    Include/GameNetwork/GenOnline/GenOnlineTransport.h
    Include/GameNetwork/GenOnline/AntiCheat/GenOnlineAntiCheat.h
    Include/GameNetwork/GenOnline/Provider/GenOnlineGameHooks.h
    Include/GameNetwork/GenOnline/Provider/GenOnlineNetworkOverlay.h
    Include/GameNetwork/GenOnline/GenOnlineLocalApiPipe.h
    Include/GameNetwork/GenOnline/Provider/GenOnlinePluginHost.h
    Include/GameNetwork/GenOnline/Provider/GenOnlinePluginKeys.h
    Include/GameNetwork/GenOnline/Provider/GenOnlinePluginPlatform.h
    Include/GameNetwork/GenOnline/Provider/GenOnlinePluginTrust.h
    Include/GameNetwork/GenOnline/Provider/GenOnlineProviderFactory.h
    Include/GameNetwork/GenOnline/Provider/GenOnlineResults.h
    Include/GameNetwork/GenOnline/Realtime/RealtimeHubSession.h
    Include/GameNetwork/GenOnline/Realtime/RealtimeMessages.h
    Include/GameNetwork/GenOnline/Realtime/RealtimeProtocol.h
    Include/GameNetwork/GenOnline/Realtime/RealtimeSignIn.h
    Include/GameNetwork/GenOnline/GenOnlineSignIn.h
    Include/GameNetwork/GenOnline/GenOnlineAccounts.h
    Include/GameNetwork/GenOnline/GenOnlineQRCode.h
    Include/GameNetwork/GenOnline/GenOnlineRealtimeBridge.h
    Include/GameNetwork/GenOnline/WifiLowLatency.h
    Include/GameNetwork/GenOnline/GenOnlineSlots.h
    Include/GameNetwork/GenOnline/GenOnlineMatchEvents.h
    Source/GameNetwork/GenOnline/CredentialStore.cpp
    Source/GameNetwork/GenOnline/DiscordRichPresence.cpp
    Source/GameNetwork/GenOnline/GenOnlineHelpers.cpp
    Source/GameNetwork/GenOnline/GenOnlineGame.cpp
    Source/GameNetwork/GenOnline/GenOnlineSlots.cpp
    Include/GameNetwork/GenOnline/GenOnlineMemoryLog.h
    Source/GameNetwork/GenOnline/GenOnlineMemoryLog.cpp
    Source/GameNetwork/GenOnline/GenOnlineMatchEvents.cpp
    Source/GameNetwork/GenOnline/ProxyLogin.cpp
    Source/GameNetwork/GenOnline/ServiceConnectionPolicy.cpp
    Source/GameNetwork/GenOnline/ServiceEndpointPolicy.cpp
    Source/GameNetwork/GenOnline/GenOnlineClientDescription.cpp
    Source/GameNetwork/GenOnline/GenOnlineClientFile.cpp
    Source/GameNetwork/GenOnline/GenOnlineGameFolder.cpp
    Source/GameNetwork/GenOnline/GenOnlineMapArchive.cpp
    Source/GameNetwork/GenOnline/GenOnlineChatFilterList.cpp
    Source/GameNetwork/GenOnline/GenOnlineOptionValues.cpp
    Source/GameNetwork/GenOnline/GenOnlineContentTables.cpp
    Source/GameNetwork/GenOnline/GenOnlineRegionPing.cpp
    Source/GameNetwork/GenOnline/GenOnlinePluginRoles.cpp
    Source/GameNetwork/GenOnline/GenOnlineSettings.cpp
    Source/GameNetwork/GenOnline/HTTP/HTTPManager.cpp
    Source/GameNetwork/GenOnline/HTTP/HTTPRequest.cpp
    Source/GameNetwork/GenOnline/ConnectionRating.cpp
    Source/GameNetwork/GenOnline/LinkHealth.cpp
    Source/GameNetwork/GenOnline/MatchKeys.cpp
    Source/GameNetwork/GenOnline/GenOnlinePermissionTicket.cpp
    Source/GameNetwork/GenOnline/NetworkMesh.cpp
    Source/GameNetwork/GenOnline/PacketFeedback.cpp
    Source/GameNetwork/GenOnline/GenOnlineInit.cpp
    Source/GameNetwork/GenOnline/GenOnlineAnticheatKind.cpp
    Source/GameNetwork/GenOnline/GenOnlineAuth.cpp
    Source/GameNetwork/GenOnline/GenOnlineReleaseBuild.cpp
    Source/GameNetwork/GenOnline/GenOnlineReplayGenerations.cpp
    Source/GameNetwork/GenOnline/GenOnlineSignIn.cpp
    Source/GameNetwork/GenOnline/GenOnlineAccounts.cpp
    Source/GameNetwork/GenOnline/GenOnlineQRCode.cpp
    Source/GameNetwork/GenOnline/Vendor/qrcodegen/qrcodegen.cpp
    Source/GameNetwork/GenOnline/Vendor/qrcodegen/qrcodegen.hpp
    Source/GameNetwork/GenOnline/GenOnlineRealtimeBridge.cpp
    Source/GameNetwork/GenOnline/GenOnlineLobbyInterface.cpp
    Source/GameNetwork/GenOnline/GenOnlineMainMenuUtils.cpp
    Source/GameNetwork/GenOnline/GenOnlineModeration.cpp
    Source/GameNetwork/GenOnline/GenOnlineRoomsInterface.cpp
    Source/GameNetwork/GenOnline/GenOnlineStatsInterface.cpp
    Source/GameNetwork/GenOnline/GenOnlineSocialInterface.cpp
    Source/GameNetwork/GenOnline/GenOnlineMatchmakingInterface.cpp
    Source/GameNetwork/GenOnline/GenOnlineBotRunner.cpp
    Source/GameNetwork/GenOnline/GenOnlineRelaunch.cpp
    Source/GameNetwork/GenOnline/GenOnlineTransport.cpp
    Source/GameNetwork/GenOnline/Provider/GenOnlineGameHooks.cpp
    Source/GameNetwork/GenOnline/Provider/GenOnlineNetworkOverlay.cpp
    Source/GameNetwork/GenOnline/AntiCheat/GenOnlineAntiCheat.cpp
    Source/GameNetwork/GenOnline/GenOnlineLocalApiPipe.cpp
    Source/GameNetwork/GenOnline/Provider/GenOnlinePluginHost.cpp
    Source/GameNetwork/GenOnline/Provider/GenOnlinePluginTrust.cpp
    Source/GameNetwork/GenOnline/Provider/GenOnlineProviderFactory.cpp
    Source/GameNetwork/GenOnline/WifiLowLatency.cpp
)

# A browser cannot send UDP, so the web build replaces the GameNetworkingSockets peer layer and plays offline only.
if(EMSCRIPTEN)
    list(REMOVE_ITEM GAMEENGINE_SRC
        Source/GameNetwork/PeerTransport/GnsPeerNetwork.cpp
        Source/GameNetwork/PeerTransport/GnsPeerTransport.cpp
    )
    list(APPEND GAMEENGINE_SRC Source/GameNetwork/PeerTransport/GnsPeerWeb.cpp Source/Common/Web/WebExit.cpp)
    if(NOT GENONLINE_WEB_NODE)
        list(APPEND GAMEENGINE_SRC Source/Common/Web/WebFileSystem.cpp)
    endif()
endif()

genonline_platform_sources(GenOnlinePluginPlatform GAMEENGINE_SRC
    ADAPTER Win32 Source/GameNetwork/GenOnline/Provider/GenOnlinePluginPlatformWin32.cpp
    ADAPTER Dlopen Source/GameNetwork/GenOnline/Provider/GenOnlinePluginPlatformDlopen.cpp
    ADAPTER Null Source/GameNetwork/GenOnline/Provider/GenOnlinePluginPlatformNull.cpp
)

genonline_platform_sources(GenOnlinePluginKeys GAMEENGINE_SRC
    ADAPTER Team Source/GameNetwork/GenOnline/Provider/GenOnlinePluginKeysTeam.cpp
    ADAPTER BuildParameter Source/GameNetwork/GenOnline/Provider/GenOnlinePluginKeysBuildParameter.cpp
    ADAPTER Null Source/GameNetwork/GenOnline/Provider/GenOnlinePluginKeysNull.cpp
)

genonline_platform_adapter(GenOnlinePluginPlatform GENONLINE_PLUGIN_PLATFORM_ADAPTER)
if(GENONLINE_PLUGIN_PLATFORM_ADAPTER STREQUAL "Dlopen")
    list(APPEND GAMEENGINE_SRC Include/GameNetwork/GenOnline/Provider/GenOnlinePluginDlopenSystem.h)
    genonline_platform_sources(GenOnlinePluginDlopenSystem GAMEENGINE_SRC
        ADAPTER Dyld Source/GameNetwork/GenOnline/Provider/GenOnlinePluginDlopenSystemDyld.cpp
        ADAPTER Procfs Source/GameNetwork/GenOnline/Provider/GenOnlinePluginDlopenSystemProcfs.cpp
        ADAPTER Null Source/GameNetwork/GenOnline/Provider/GenOnlinePluginDlopenSystemNull.cpp
    )
endif()

genonline_platform_sources(GenOnlineCRuntimeFailureHandlers GAMEENGINE_SRC
    ADAPTER Win32 Source/GameNetwork/GenOnline/GenOnlineCRuntimeFailureHandlersWin32.cpp
    ADAPTER Null Source/GameNetwork/GenOnline/GenOnlineCRuntimeFailureHandlersNull.cpp
)

genonline_platform_sources(GenOnlineCharacterLocale GAMEENGINE_SRC
    ADAPTER Utf8 Source/GameNetwork/GenOnline/GenOnlineCharacterLocaleUtf8.cpp
    ADAPTER Null Source/GameNetwork/GenOnline/GenOnlineCharacterLocaleNull.cpp
)

genonline_platform_sources(GenOnlineStaticDetailLevel GAMEENGINE_SRC
    ADAPTER VideoChip Source/Common/GenOnlineStaticDetailLevelVideoChip.cpp
    ADAPTER Null Source/Common/GenOnlineStaticDetailLevelNull.cpp
)

genonline_platform_sources(GenOnlineCrashReports GAMEENGINE_SRC
    ADAPTER Win32 Source/GameNetwork/GenOnline/GenOnlineCrashReportsWin32.cpp
    ADAPTER Signal Source/GameNetwork/GenOnline/GenOnlineCrashReportsSignal.cpp
    ADAPTER Null Source/GameNetwork/GenOnline/GenOnlineCrashReportsNull.cpp
)

# Sets out_var to the Sentry crash daemon that vcpkg built, empty when the crash report adapter of the build runs none.
# The game ships it beside itself as CrashReportHandler.
function(genonline_crash_daemon out_var)
    genonline_platform_adapter(GenOnlineCrashReports adapter)
    set(daemon "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/tools/sentry-native/sentry-crash${CMAKE_EXECUTABLE_SUFFIX}")
    if(adapter STREQUAL "Null" OR NOT EXISTS "${daemon}")
        set(daemon "")
    endif()

    set(${out_var} "${daemon}" PARENT_SCOPE)
endfunction()

macro(genonline_core_gameengine_targets)
    target_include_directories(corei_gameengine_public INTERFACE
        Include/GameNetwork/GenOnline/Vendor/
    )

    # Generals Online networking dependencies, provided by vcpkg (see vcpkg.json).
    if(NOT IS_VS6_BUILD)
        # The browser has no native sockets and no native crash handler, so the web build links neither of them.
        find_package(CURL CONFIG REQUIRED)
        set(_genonline_native_service_libs CURL::libcurl)
        if(NOT EMSCRIPTEN)
            find_package(GameNetworkingSockets CONFIG REQUIRED)
            find_package(sentry CONFIG REQUIRED)
            list(APPEND _genonline_native_service_libs
                GameNetworkingSockets::GameNetworkingSockets_s
                sentry::sentry
            )
        else()
            list(APPEND _genonline_native_service_libs genonline_gns_headers)
        endif()
        # A checkout of genonline-plugin-sdk stands in for the vcpkg port on platforms where vcpkg does not build it.
        set(GENONLINE_PLUGIN_SDK_DIR "" CACHE PATH "Checkout of genonline-plugin-sdk used instead of the vcpkg port")
        if(GENONLINE_PLUGIN_SDK_DIR AND NOT TARGET GenOnline::PluginApi)
            add_library(GenOnline::PluginApi INTERFACE IMPORTED)
            set_target_properties(GenOnline::PluginApi PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${GENONLINE_PLUGIN_SDK_DIR}/include")
        elseif(NOT TARGET GenOnline::PluginApi)
            find_package(genonline-plugin-sdk CONFIG REQUIRED)
        endif()
        include(${CMAKE_SOURCE_DIR}/GenOnline/cmake/monocypher.cmake)
        # Off Windows the sign-in and the plugin checks hash with OpenSSL in place of bcrypt.
        if(NOT WIN32)
            find_package(OpenSSL REQUIRED)
            target_link_libraries(corei_gameengine_public INTERFACE OpenSSL::Crypto)
        endif()
        # The credential store keeps the GO logins in the macOS keychain.
        if(APPLE)
            target_link_libraries(corei_gameengine_public INTERFACE "-framework Security" "-framework CoreFoundation")
        endif()

        target_link_libraries(corei_gameengine_public INTERFACE
            ${_genonline_native_service_libs}
            GenOnline::PluginApi
            $<$<PLATFORM_ID:Windows>:bcrypt>
            ${CMAKE_DL_LIBS}
            monocypher
            stb
        )

        # Lets a build without plugin signing keys load unsigned GenOnline plugins with a warning. A build with a key
        # refuses unsigned plugins anyway. The option is off by default and no preset and no CI workflow turns it on.
        option(GENONLINE_ALLOW_UNSIGNED_PLUGINS "Load unsigned GenOnline plugins in builds without plugin signing keys" OFF)
        if(GENONLINE_ALLOW_UNSIGNED_PLUGINS)
            target_compile_definitions(corei_gameengine_public INTERFACE GENONLINE_ALLOW_UNSIGNED_PLUGINS)
        endif()

        # The services a build uses when settings.client.json names none, live, test or dev. Empty leaves it to the release
        # tag (a release candidate uses test, anything else live) and a debug build uses dev.
        set(GENONLINE_ENVIRONMENT "" CACHE STRING "Default services of the build: live, test or dev. Empty follows the release tag.")
        set_property(CACHE GENONLINE_ENVIRONMENT PROPERTY STRINGS "" live test dev)
        if(NOT GENONLINE_ENVIRONMENT STREQUAL "")
            if(NOT GENONLINE_ENVIRONMENT MATCHES "^(live|test|dev)$")
                message(FATAL_ERROR "GENONLINE_ENVIRONMENT must be empty, live, test or dev")
            endif()
            string(TOUPPER "${GENONLINE_ENVIRONMENT}" _genonline_environment_upper)
            target_compile_definitions(corei_gameengine_public INTERFACE GENONLINE_BUILD_ENVIRONMENT_${_genonline_environment_upper})
        endif()

        # Release builds send crash reports to the GlitchTip project genonline-client by default. Debug builds never send them.
        # An empty DSN turns crash reports off. The key in the DSN is public by design.
        set(GENONLINE_SENTRY_DSN "https://54558e0eda1648a3994a73de9118c2e2@errors.generals.online/1" CACHE STRING "Crash report DSN of release builds, empty turns crash reports off")
        if(NOT GENONLINE_SENTRY_DSN)
            message(WARNING "GENONLINE_SENTRY_DSN is empty, so this build folder sends no crash reports. Pass -DGENONLINE_SENTRY_DSN=<url> or delete the GENONLINE_SENTRY_DSN entry from CMakeCache.txt to restore them.")
        endif()
        if(GENONLINE_SENTRY_DSN MATCHES "[\"\\]")
            message(FATAL_ERROR "GENONLINE_SENTRY_DSN must not contain quotes or backslashes")
        endif()
        set(GENONLINE_CRASH_REPORT_CONFIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/GenOnlineCrashReportConfig")
        file(CONFIGURE OUTPUT "${GENONLINE_CRASH_REPORT_CONFIG_DIR}/GenOnlineCrashReportConfig.h"
            CONTENT "#pragma once\n#define GENONLINE_SENTRY_DSN \"@GENONLINE_SENTRY_DSN@\"\n"
            @ONLY)
        target_include_directories(corei_gameengine_public INTERFACE "${GENONLINE_CRASH_REPORT_CONFIG_DIR}")
    endif()

    # The BuildParameter adapter of GenOnlinePluginKeys trusts the minisign public keys that the build pipeline passes,
    # the base64 line that starts with RW. The pipeline that signs the plugin manifests passes its own key.
    genonline_platform_adapter(GenOnlinePluginKeys _genonline_plugin_keys_adapter)
    if(_genonline_plugin_keys_adapter STREQUAL "BuildParameter")
        set(GENONLINE_PLUGIN_PUBLIC_KEY_CURRENT "" CACHE STRING "Minisign public key that signs the plugin manifests of a BuildParameter build")
        set(GENONLINE_PLUGIN_PUBLIC_KEY_NEXT "" CACHE STRING "Minisign public key that replaces the current one, empty for none")
        if(NOT GENONLINE_PLUGIN_PUBLIC_KEY_CURRENT MATCHES "^RW[A-Za-z0-9+/]+=*$")
            message(FATAL_ERROR "The BuildParameter plugin keys need GENONLINE_PLUGIN_PUBLIC_KEY_CURRENT, a minisign public key that starts with RW")
        endif()
        if(NOT GENONLINE_PLUGIN_PUBLIC_KEY_NEXT MATCHES "^(RW[A-Za-z0-9+/]+=*)?$")
            message(FATAL_ERROR "GENONLINE_PLUGIN_PUBLIC_KEY_NEXT must be empty or a minisign public key that starts with RW")
        endif()
        set(GENONLINE_PLUGIN_KEYS_CONFIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/GenOnlinePluginKeysConfig")
        file(CONFIGURE OUTPUT "${GENONLINE_PLUGIN_KEYS_CONFIG_DIR}/GenOnlinePluginKeysConfig.h"
            CONTENT "#pragma once\n#define GENONLINE_PLUGIN_PUBLIC_KEY_CURRENT \"@GENONLINE_PLUGIN_PUBLIC_KEY_CURRENT@\"\n#define GENONLINE_PLUGIN_PUBLIC_KEY_NEXT \"@GENONLINE_PLUGIN_PUBLIC_KEY_NEXT@\"\n"
            @ONLY)
        target_include_directories(corei_gameengine_public INTERFACE "${GENONLINE_PLUGIN_KEYS_CONFIG_DIR}")
    endif()
endmacro()

# The upstream file creates the targets after this point, so this part runs once it is done.
cmake_language(DEFER CALL genonline_core_gameengine_targets)
