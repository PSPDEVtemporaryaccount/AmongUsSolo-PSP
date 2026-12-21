cmake_minimum_required(VERSION 3.21)
project(AmongUsPSPTransport C)

include(ExternalProject)
find_program(PATCH_EXECUTABLE patch REQUIRED)

set(PSP ON CACHE BOOL "Build the owned transport for PSP" FORCE)
set(TILEFINCH_PSP_HTTP2 OFF CACHE BOOL "Use HTTP/1.1 only for this small updater" FORCE)
set(TILEFINCH_PSP_SECTIONED_ZLIB OFF CACHE BOOL "Use the PSP SDK zlib" FORCE)
set(TILEFINCH_PSP_TRANSPORT_LTO ON CACHE BOOL "Optimize the transport for PSP memory limits" FORCE)
set(TILEFINCH_PSP_TRANSPORT_CACHE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cache"
    CACHE PATH "Verified source archive cache" FORCE)

include(cmake/PspOwnedTransport.cmake)

add_custom_target(amongus_psp_transport
    DEPENDS
        tilefinch_psp_mbedtls
        tilefinch_psp_curl
        tilefinch_psp_entropy
        tilefinch_psp_entropy_mbedtls)
