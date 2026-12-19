  pkg_check_modules (LIBBLADERF_PKG libbladeRF)
  find_path(LIBBLADERF_INCLUDE_DIRS NAMES libbladeRF.h
    PATHS
    ${LIBBLADERF_PKG_INCLUDE_DIRS}
    /usr/include
    /usr/local/include
  )

  find_library(LIBBLADERF_LIBRARIES NAMES bladeRF
    PATHS
    ${LIBBLADERF_PKG_LIBRARY_DIRS}
    /usr/lib
    /usr/local/lib
  )

if(LIBBLADERF_INCLUDE_DIRS AND LIBBLADERF_LIBRARIES)
  include(CheckCXXSourceCompiles)
  include(CheckCXXSourceRuns)
  include(CMakePushCheckState)
  cmake_push_check_state(RESET)
  set(CMAKE_REQUIRED_INCLUDES ${LIBBLADERF_INCLUDE_DIRS})
  set(CMAKE_REQUIRED_LIBRARIES ${LIBBLADERF_LIBRARIES})
  unset(LIBBLADERF_API_COMPATIBLE CACHE)
  set(LIBBLADERF_API_PROBE "
    #include <libbladeRF.h>
    #if !defined(LIBBLADERF_API_VERSION) || LIBBLADERF_API_VERSION < 0x02060100
    #error libbladeRF API is too old
    #endif
    int main() {
      bladerf_format format = BLADERF_FORMAT_SC16_Q11_PACKED;
      (void)format;
      auto volatile feature_api = &bladerf_enable_feature;
      (void)feature_api;
      struct bladerf_version version;
      bladerf_version(&version);
      return version.major < 2 ||
             (version.major == 2 && version.minor < 6) ||
             (version.major == 2 && version.minor == 6 && version.patch < 1);
    }")
  if(CMAKE_CROSSCOMPILING)
    check_cxx_source_compiles("${LIBBLADERF_API_PROBE}" LIBBLADERF_API_COMPATIBLE)
  else()
    check_cxx_source_runs("${LIBBLADERF_API_PROBE}" LIBBLADERF_API_COMPATIBLE)
  endif()
  cmake_pop_check_state()
  if(NOT LIBBLADERF_API_COMPATIBLE)
    message(FATAL_ERROR "libbladeRF >= 2.6.1 headers and matching library are required; check LIBBLADERF_INCLUDE_DIRS and LIBBLADERF_LIBRARIES")
  endif()
  set(LIBBLADERF_FOUND TRUE CACHE INTERNAL "libbladeRF found")
  message(STATUS "Found libbladeRF: ${LIBBLADERF_INCLUDE_DIRS}, ${LIBBLADERF_LIBRARIES}")
else(LIBBLADERF_INCLUDE_DIRS AND LIBBLADERF_LIBRARIES)
  set(LIBBLADERF_FOUND FALSE CACHE INTERNAL "libbladeRF found")
  message(STATUS "libbladeRF not found.")
endif(LIBBLADERF_INCLUDE_DIRS AND LIBBLADERF_LIBRARIES)

mark_as_advanced(LIBBLADERF_LIBRARIES LIBBLADERF_INCLUDE_DIRS)
