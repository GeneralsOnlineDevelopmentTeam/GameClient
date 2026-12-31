# Generals Online settings of the root CMakeLists.txt, included before the Core and game directories.

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}")
include(${CMAKE_CURRENT_LIST_DIR}/third-party-notices.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/platform-profiles.cmake)
if(EMSCRIPTEN)
    include(${CMAKE_CURRENT_LIST_DIR}/web.cmake)
endif()

# Off Windows the compat shims stand in for the Windows SDK headers the game includes.
if(NOT WIN32)
    include_directories(BEFORE "${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/compat/win32_shims")
endif()

# GameSpy defines min and max macros, and libstdc++ headers break on them. Its headers are wrapped to remove them.
if(UNIX AND NOT APPLE)
    include_directories(BEFORE "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/compat/gamespy_wrap>")
endif()

# Off Windows the registry reads and writes an INI file, and the legacy RegistryClass is a stub.
if(NOT WIN32)
    cmake_language(DEFER CALL target_sources core_wwlib PRIVATE
        "${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WWLib/registryini.cpp"
        "${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WWLib/registry_unix_stub.cpp"
    )
endif()

set(RTS_NEEDS_LEGACY_MEDIA TRUE)
if(RTS_BUILD_OPTION_MODERN_MEDIA AND NOT RTS_BUILD_OPTION_LEGACY_MEDIA AND NOT RTS_BUILD_GENERALS_TOOLS AND
   NOT RTS_BUILD_ZEROHOUR_TOOLS AND NOT RTS_BUILD_CORE_EXTRAS)
    set(RTS_NEEDS_LEGACY_MEDIA FALSE)
endif()

# Generals Online code in Core and its libraries checks this, so every target needs it.
add_compile_definitions(GENONLINE)

# A std::mutex with the constexpr constructor crashes on a msvcp140.dll older than VS 2022 17.10, so every target opts out.
add_compile_definitions(_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR)
