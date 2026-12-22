# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or https://opensource.org/license/mit/.

find_path(CryptoPP_INCLUDE_DIR NAMES cryptopp/config_ver.h)
set(_factor_saved_library_suffixes ${CMAKE_FIND_LIBRARY_SUFFIXES})
set(CMAKE_FIND_LIBRARY_SUFFIXES ${CMAKE_STATIC_LIBRARY_SUFFIX})
find_library(CryptoPP_LIBRARY NAMES cryptopp crypto++)
set(CMAKE_FIND_LIBRARY_SUFFIXES ${_factor_saved_library_suffixes})
unset(_factor_saved_library_suffixes)

if(CryptoPP_INCLUDE_DIR)
  file(STRINGS "${CryptoPP_INCLUDE_DIR}/cryptopp/config_ver.h" _cryptopp_version_line
    REGEX "^#define CRYPTOPP_VERSION[ \t]+[0-9]+")
  string(REGEX MATCH "CRYPTOPP_VERSION[ \t]+([0-9]+)" _cryptopp_version_match "${_cryptopp_version_line}")
  if(CMAKE_MATCH_1)
    math(EXPR _cryptopp_major "${CMAKE_MATCH_1} / 100")
    math(EXPR _cryptopp_minor "(${CMAKE_MATCH_1} / 10) % 10")
    math(EXPR _cryptopp_patch "${CMAKE_MATCH_1} % 10")
    set(CryptoPP_VERSION "${_cryptopp_major}.${_cryptopp_minor}.${_cryptopp_patch}")
  endif()
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(CryptoPP
  REQUIRED_VARS CryptoPP_INCLUDE_DIR CryptoPP_LIBRARY
  VERSION_VAR CryptoPP_VERSION
)

if(CryptoPP_FOUND AND NOT TARGET CryptoPP::CryptoPP)
  add_library(CryptoPP::CryptoPP UNKNOWN IMPORTED)
  set_target_properties(CryptoPP::CryptoPP PROPERTIES
    IMPORTED_LOCATION "${CryptoPP_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${CryptoPP_INCLUDE_DIR}"
  )
endif()

mark_as_advanced(CryptoPP_INCLUDE_DIR CryptoPP_LIBRARY)
