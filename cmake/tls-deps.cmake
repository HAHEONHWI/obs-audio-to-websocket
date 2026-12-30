# Fetch IXWebSocket and configure a platform TLS backend.
# macOS: SecureTransport (system trust store, no OpenSSL bundle)
# Windows: Mbed TLS (system certificate store)
# Linux: OpenSSL (system trust store)

include_guard(GLOBAL)
include(FetchContent)

set(IXWEBSOCKET_INSTALL OFF CACHE BOOL "" FORCE)
set(USE_TLS ON CACHE BOOL "" FORCE)
set(USE_ZLIB OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

if(APPLE)
  set(USE_SECURE_TRANSPORT ON CACHE BOOL "" FORCE)
  set(USE_OPEN_SSL OFF CACHE BOOL "" FORCE)
  set(USE_MBED_TLS OFF CACHE BOOL "" FORCE)
elseif(WIN32)
  set(USE_MBED_TLS ON CACHE BOOL "" FORCE)
  set(USE_OPEN_SSL OFF CACHE BOOL "" FORCE)
  set(USE_SECURE_TRANSPORT OFF CACHE BOOL "" FORCE)

  set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
  set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
  set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
  set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(mbedtls GIT_REPOSITORY https://github.com/Mbed-TLS/mbedtls.git GIT_TAG v3.6.2 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(mbedtls)

  set(MBEDTLS_FOUND TRUE CACHE BOOL "" FORCE)
  set(MBEDTLS_INCLUDE_DIRS "${mbedtls_SOURCE_DIR}/include" CACHE PATH "" FORCE)
  set(MBEDTLS_LIBRARIES mbedtls mbedx509 mbedcrypto)
  set(MBEDTLS_VERSION_GREATER_THAN_3 TRUE CACHE BOOL "" FORCE)
else()
  set(USE_OPEN_SSL ON CACHE BOOL "" FORCE)
  set(USE_MBED_TLS OFF CACHE BOOL "" FORCE)
  set(USE_SECURE_TRANSPORT OFF CACHE BOOL "" FORCE)
  find_package(OpenSSL REQUIRED)
endif()

FetchContent_Declare(
  ixwebsocket
  GIT_REPOSITORY https://github.com/machinezone/IXWebSocket.git
  GIT_TAG v11.4.5
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(ixwebsocket)

if(WIN32 AND TARGET ixwebsocket)
  target_compile_definitions(ixwebsocket PRIVATE IXWEBSOCKET_USE_MBED_TLS_MIN_VERSION_3)
  target_include_directories(ixwebsocket PUBLIC "${mbedtls_SOURCE_DIR}/include")
  target_link_libraries(ixwebsocket PRIVATE mbedtls mbedx509 mbedcrypto)
endif()

foreach(
  _thirdparty
  ixwebsocket
  mbedtls
  mbedx509
  mbedcrypto
  everest
  p256m
)
  if(TARGET ${_thirdparty})
    if(MSVC)
      target_compile_options(${_thirdparty} PRIVATE /w)
    else()
      target_compile_options(${_thirdparty} PRIVATE -w -Wno-error)
    endif()
    set_target_properties(
      ${_thirdparty}
      PROPERTIES
        XCODE_ATTRIBUTE_GCC_TREAT_WARNINGS_AS_ERRORS NO
        XCODE_ATTRIBUTE_CLANG_WARN_DOCUMENTATION_COMMENTS NO
        COMPILE_WARNING_AS_ERROR OFF
        POSITION_INDEPENDENT_CODE ON
    )
  endif()
endforeach()

function(obs_audio_to_websocket_link_tls target)
  target_link_libraries(${target} PRIVATE ixwebsocket)
  if(ixwebsocket_SOURCE_DIR)
    target_include_directories(${target} SYSTEM PRIVATE "${ixwebsocket_SOURCE_DIR}")
  endif()
  if(APPLE)
    target_link_libraries(${target} PRIVATE "-framework Foundation" "-framework Security")
  elseif(WIN32)
    target_link_libraries(
      ${target}
      PRIVATE mbedtls mbedx509 mbedcrypto Crypt32 ws2_32
    )
  else()
    target_link_libraries(${target} PRIVATE OpenSSL::SSL OpenSSL::Crypto)
  endif()
endfunction()
