cmake_minimum_required(VERSION 3.21)
if(NOT DEFINED PATCH_SOURCE_DIR)
    message(FATAL_ERROR "PATCH_SOURCE_DIR is required")
endif()

set(_file "${PATCH_SOURCE_DIR}/library/platform_util.c")
if(NOT EXISTS "${_file}")
    message(FATAL_ERROR "Mbed TLS platform_util.c is missing: ${_file}")
endif()

file(READ "${_file}" _content)
set(_marker "#elif defined(__PSP__) || defined(__psp__)")
string(FIND "${_content}" "${_marker}" _already)
if(NOT _already EQUAL -1)
    return()
endif()

set(_needle [=[#else
#error "No mbedtls_ms_time available"
#endif]=])
set(_replacement [=[#elif defined(__PSP__) || defined(__psp__)
#include <sys/time.h>
mbedtls_ms_time_t mbedtls_ms_time(void)
{
    struct timeval tv;
    if (gettimeofday(&tv, NULL) != 0) {
        return (mbedtls_ms_time_t) time(NULL) * 1000;
    }
    return (mbedtls_ms_time_t) tv.tv_sec * 1000
         + (mbedtls_ms_time_t) tv.tv_usec / 1000;
}
#else
#error "No mbedtls_ms_time available"
#endif]=])

string(FIND "${_content}" "${_needle}" _position)
if(_position EQUAL -1)
    message(FATAL_ERROR "Could not find Mbed TLS unsupported-platform time branch")
endif()

string(REPLACE "${_needle}" "${_replacement}" _content "${_content}")
file(WRITE "${_file}" "${_content}")
