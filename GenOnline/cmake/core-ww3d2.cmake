# The sound render object needs WWAudio, which only legacy media builds.
if(NOT RTS_NEEDS_LEGACY_MEDIA)
    list(REMOVE_ITEM WW3D2_SRC soundrobj.cpp soundrobj.h)
endif()

# Without D3DX the D3DX matrix functions come from D3DXMathBgfx.cpp.
if(NOT GGC_HAS_D3DX)
    list(APPEND WW3D2_SRC D3DXMathBgfx.cpp)
endif()

# Only a build with the D3D8 runtime compiles the D3D8 backend.
if(NOT GGC_HAS_D3D8)
    list(REMOVE_ITEM WW3D2_SRC Backend/DX8Backend.cpp)
endif()

# Every backend except dx8 translates the fixed function state through these API neutral sources.
if(NOT GGC_RENDER_BACKEND STREQUAL "dx8")
    list(APPEND WW3D2_SRC
        FixedFunctionState.cpp
        FixedFunctionState.h
        Backend/FixedFunctionTranslation.h
        Backend/FixedFunctionTranslation.cpp
    )
endif()

if(GGC_HAS_BGFX)
    include(${CMAKE_CURRENT_LIST_DIR}/core-ww3d2-bgfx.cmake)
endif()

# A multi build forwards each Renderer call to the backend picked at startup.
if(GGC_RENDER_MULTI_BACKEND)
    list(APPEND WW3D2_SRC
        Backend/RendererDispatch.cpp
        RenderBackend.h
        RenderBackendFriends.h
        RendererMethods.inl
    )
endif()

# The D3D9Ex render backend translates the D3D8 calls of DX8Wrapper. VC6 builds stay on D3D8, bgfx builds use neither.
if(NOT IS_VS6_BUILD AND GGC_HAS_D3D8)
    include(${CMAKE_CURRENT_LIST_DIR}/genonline-d3d8to9.cmake)
    # corei_ww3d2 is declared after this file is included, so the link waits for the end of the directory.
    cmake_language(DEFER CALL target_link_libraries corei_ww3d2 INTERFACE genonline_d3d8to9)
endif()

# The Linux font renderer reads system fonts through FreeType and Fontconfig. A browser has no system fonts.
if(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
    find_package(Freetype REQUIRED)
    find_package(Fontconfig REQUIRED)
    cmake_language(DEFER CALL target_link_libraries corei_ww3d2 INTERFACE Freetype::Freetype Fontconfig::Fontconfig)
endif()

# The web font renderer loads the embedded UI fonts through the FreeType port of Emscripten.
if(EMSCRIPTEN)
    cmake_language(DEFER CALL target_compile_options corei_ww3d2 INTERFACE -sUSE_FREETYPE=1)
    cmake_language(DEFER CALL target_link_options corei_ww3d2 INTERFACE -sUSE_FREETYPE=1)
endif()

# The sorting pool batches its depth sorted triangles when GENONLINE_PARTICLE_BATCH is set.
list(APPEND WW3D2_SRC GenOnlineSortedBatch.cpp GenOnlineSortedBatch.h)

# Camera facing particles reach the sorting pool as one record each.
list(APPEND WW3D2_SRC GenOnlineDepthSort.h GenOnlineParticleSprites.cpp GenOnlineParticleSprites.h)
