# Generals Online is built into both games, like Zero Hour
include(${CMAKE_SOURCE_DIR}/GenOnline/cmake/localapi.cmake)

macro(genonline_generals_gameengine_targets)
    genonline_localapi_proto(g_localapi_proto g_gameengine)
endmacro()

cmake_language(DEFER CALL genonline_generals_gameengine_targets)

add_compile_definitions(GENONLINE)
