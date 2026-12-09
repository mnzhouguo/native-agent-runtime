include(FetchContent)

# libcurl 8.11.1 — cross-platform HTTP client (default stack).
# Evaluation: mature, portable, common HTTP API, MIT-like license, pin exact version.
# Windows uses Schannel; other platforms use curl's default SSL backend.
set(BUILD_CURL_EXE OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(CURL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
set(CURL_ENABLE_SSL ON CACHE BOOL "" FORCE)
set(HTTP_ONLY ON CACHE BOOL "" FORCE)

if(WIN32)
    set(CURL_USE_SCHANNEL ON CACHE BOOL "" FORCE)
    set(CURL_USE_OPENSSL OFF CACHE BOOL "" FORCE)
endif()

set(_nar_curl_tarball "${CMAKE_SOURCE_DIR}/third_party/curl-8.11.1.tar.gz")
if(EXISTS "${_nar_curl_tarball}")
    set(_nar_curl_url "${_nar_curl_tarball}")
else()
    set(_nar_curl_url "https://curl.se/download/curl-8.11.1.tar.gz")
endif()

FetchContent_Declare(
    curl
    URL "${_nar_curl_url}"
    URL_HASH SHA256=a889ac9dbba3644271bd9d1302b5c22a088893719b72be3487bc3d401e5c4e80
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(curl)
