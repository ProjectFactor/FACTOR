# Copyright (c) 2026 The FACTOR developers
# Distributed under the MIT software license, see the accompanying
# file COPYING or https://opensource.org/license/mit/.

find_path(GMP_INCLUDE_DIR NAMES gmp.h)
find_path(GMPXX_INCLUDE_DIR NAMES gmpxx.h)
set(_factor_saved_library_suffixes ${CMAKE_FIND_LIBRARY_SUFFIXES})
set(CMAKE_FIND_LIBRARY_SUFFIXES ${CMAKE_STATIC_LIBRARY_SUFFIX})
find_library(GMP_LIBRARY NAMES gmp)
find_library(GMPXX_LIBRARY NAMES gmpxx)
set(CMAKE_FIND_LIBRARY_SUFFIXES ${_factor_saved_library_suffixes})
unset(_factor_saved_library_suffixes)

if(GMP_INCLUDE_DIR)
  file(STRINGS "${GMP_INCLUDE_DIR}/gmp.h" _gmp_version_lines
    REGEX "^#define __GNU_MP_VERSION(_MINOR|_PATCHLEVEL)?[ \t]+[0-9]+")
  string(REGEX MATCH "__GNU_MP_VERSION[ \t]+([0-9]+)" _gmp_major "${_gmp_version_lines}")
  set(_gmp_major "${CMAKE_MATCH_1}")
  string(REGEX MATCH "__GNU_MP_VERSION_MINOR[ \t]+([0-9]+)" _gmp_minor "${_gmp_version_lines}")
  set(_gmp_minor "${CMAKE_MATCH_1}")
  string(REGEX MATCH "__GNU_MP_VERSION_PATCHLEVEL[ \t]+([0-9]+)" _gmp_patch "${_gmp_version_lines}")
  set(_gmp_patch "${CMAKE_MATCH_1}")
  if(NOT "${_gmp_major}" STREQUAL "" AND NOT "${_gmp_minor}" STREQUAL "" AND NOT "${_gmp_patch}" STREQUAL "")
    set(GMP_VERSION "${_gmp_major}.${_gmp_minor}.${_gmp_patch}")
  endif()
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(GMP
  REQUIRED_VARS GMP_INCLUDE_DIR GMPXX_INCLUDE_DIR GMP_LIBRARY GMPXX_LIBRARY
  VERSION_VAR GMP_VERSION
)

if(GMP_FOUND AND NOT TARGET GMP::GMP)
  add_library(GMP::GMP UNKNOWN IMPORTED)
  set_target_properties(GMP::GMP PROPERTIES
    IMPORTED_LOCATION "${GMP_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${GMP_INCLUDE_DIR}"
  )
endif()

if(GMP_FOUND AND NOT TARGET GMP::GMPXX)
  add_library(GMP::GMPXX UNKNOWN IMPORTED)
  set_target_properties(GMP::GMPXX PROPERTIES
    IMPORTED_LOCATION "${GMPXX_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${GMPXX_INCLUDE_DIR}"
    INTERFACE_LINK_LIBRARIES GMP::GMP
  )
endif()

mark_as_advanced(GMP_INCLUDE_DIR GMPXX_INCLUDE_DIR GMP_LIBRARY GMPXX_LIBRARY)
