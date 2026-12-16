# Pinned third-party dependencies. Spec: section 2.2.
include(FetchContent)

# --- nlohmann/json ---------------------------------------------------------
set(JSON_BuildTests OFF CACHE INTERNAL "Disable nlohmann/json tests")
set(JSON_Install OFF CACHE INTERNAL "Disable nlohmann/json install rules")
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/archive/refs/tags/v3.11.3.tar.gz
    URL_HASH SHA256=0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# --- PocketFFT (header only, no CMake project upstream) --------------------
FetchContent_Declare(pocketfft
    URL https://github.com/mreineck/pocketfft/archive/2b80f5e8f323e5c5f5aa8f4f579265d9c364728d.tar.gz
    URL_HASH SHA256=32c7add122bd69bfa6d748e324a6fd4c011742c2b79cc07cb7ac27c3d8ae2e16
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(pocketfft)

add_library(pocketfft INTERFACE)
target_include_directories(pocketfft SYSTEM INTERFACE ${pocketfft_SOURCE_DIR})
target_compile_definitions(pocketfft INTERFACE POCKETFFT_NO_MULTITHREADING)

# --- CLI11 -----------------------------------------------------------------
FetchContent_Declare(CLI11
    URL https://github.com/CLIUtils/CLI11/archive/refs/tags/v2.4.2.tar.gz
    URL_HASH SHA256=f2d893a65c3b1324c50d4e682c0cdc021dd0477ae2c048544f39eed6654b699a
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(CLI11)

# --- GoogleTest (tests only) ----------------------------------------------
if(OFDM_BUILD_TESTS)
    set(INSTALL_GTEST OFF CACHE INTERNAL "Disable GoogleTest install rules")
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
        URL_HASH SHA256=7b42b4d6ed48810c5362c265a17faebe90dc2373c885e5216439d37927f02926
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(googletest)
endif()
