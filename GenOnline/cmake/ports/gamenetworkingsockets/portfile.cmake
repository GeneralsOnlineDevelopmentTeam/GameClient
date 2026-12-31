# Upstream port, pointed at the GenOnline fork of GNS until the ICE fixes are merged upstream.
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO community-outpost/genonline-networkingsockets
    REF "v1.6.1-1"
    SHA512 4bdb38aa55e37106245ee9892cde44edcbe03b45abfce3b269bce2b4ef6c68286e147d630c188adb94ac5b735fba537edc51d956696684179b606e0260b2f7bd
    HEAD_REF main
    PATCHES
        # A message queue cleared with a send still queued frees the malloc'd packet through the game's operator delete.
        steamwebrtc-free-queued-send-packets.patch
)

# MSVC names arm64 _M_ARM64, not __aarch64__, so minbase cannot tell the byte order on Windows on Arm.
set(_minbase_identify "${SOURCE_PATH}/src/public/minbase/minbase_identify.h")
file(READ "${_minbase_identify}" _minbase_identify_contents)
string(REPLACE
    "defined(__arm64__) || defined(__aarch64__) ||"
    "defined(__arm64__) || defined(__aarch64__) || defined(_M_ARM64) ||"
    _minbase_identify_contents
    "${_minbase_identify_contents}")
file(WRITE "${_minbase_identify}" "${_minbase_identify_contents}")

vcpkg_check_features(
    OUT_FEATURE_OPTIONS FEATURE_OPTIONS
    FEATURES
        ice             ENABLE_ICE
        webrtc          USE_STEAMWEBRTC
)

if("webrtc" IN_LIST FEATURES)
    # WebRTC's own source is the pinned googlesource snapshot GNS builds
    # "webrtc-lite" from (not a full gclient checkout), and is not fetchable as
    # a normal vcpkg dependency, so pull it straight into GNS's expected
    # submodule layout.
    vcpkg_from_git(
        OUT_SOURCE_PATH WEBRTC_SOURCE_PATH
        URL https://webrtc.googlesource.com/src
        REF 30a3e787948dd6cdd541773101d664b85eb332a6
        PATCHES
            # The Windows wait loop otherwise calls into a dispatcher an earlier dispatcher removed and deleted in the same pass.
            webrtc-skip-removed-dispatchers.patch
    )
    file(REMOVE_RECURSE "${SOURCE_PATH}/src/external/webrtc")
    file(COPY "${WEBRTC_SOURCE_PATH}/." DESTINATION "${SOURCE_PATH}/src/external/webrtc")

    # GNS's steamwebrtc wrapper otherwise vendors its own pinned Abseil
    # submodule for this, but this port already depends on protobuf, which
    # pulls in vcpkg's own "abseil" -- vendoring a second copy installs
    # identically-named files (absl_strings.lib etc.) that collide with it.
    # Use the one already in the tree instead of building a duplicate.
    set(_steamwebrtc_cmakelists "${SOURCE_PATH}/src/external/steamwebrtc/CMakeLists.txt")
    file(READ "${_steamwebrtc_cmakelists}" _steamwebrtc_cmakelists_contents)
    string(REPLACE
        "#find_package(absl QUIET)\nset(absl_FOUND OFF)"
        "find_package(absl CONFIG REQUIRED)\nset(absl_FOUND ON)"
        _steamwebrtc_cmakelists_contents
        "${_steamwebrtc_cmakelists_contents}")
    file(WRITE "${_steamwebrtc_cmakelists}" "${_steamwebrtc_cmakelists_contents}")
endif()

# Select static vs dynamic based on the triplet.
if("${VCPKG_LIBRARY_LINKAGE}" STREQUAL "dynamic")
    set(BUILD_SHARED_LIB ON)
    set(BUILD_STATIC_LIB OFF)
else()
    set(BUILD_SHARED_LIB OFF)
    set(BUILD_STATIC_LIB ON)
endif()

# Link the MSVC CRT statically when the CRT linkage is static.
# Not used on non-MSVC platforms, listed in MAYBE_UNUSED_VARIABLES accordingly.
if("${VCPKG_CRT_LINKAGE}" STREQUAL "static")
    set(MSVC_CRT_STATIC ON)
else()
    set(MSVC_CRT_STATIC OFF)
endif()

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        -DUSE_CRYPTO=OpenSSL
        -DBUILD_STATIC_LIB=${BUILD_STATIC_LIB}
        -DBUILD_SHARED_LIB=${BUILD_SHARED_LIB}
        -DMSVC_CRT_STATIC=${MSVC_CRT_STATIC}
        -DBUILD_TESTS=OFF
        -DBUILD_EXAMPLES=OFF
        -DBUILD_TOOLS=OFF
        ${FEATURE_OPTIONS}
    MAYBE_UNUSED_VARIABLES
        MSVC_CRT_STATIC
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH "lib/cmake/GameNetworkingSockets")
vcpkg_fixup_pkgconfig()

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/share")
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include")

vcpkg_copy_pdbs()
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
