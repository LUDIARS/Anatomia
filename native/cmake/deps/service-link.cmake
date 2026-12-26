# Service-to-service link: Celeritas carries requests, Portus holds the chain ledger and the trust
# rules. Portus comes first because Celeritas would otherwise fetch an older one.
find_package(OpenSSL 3.0 REQUIRED)
if(NOT Lorica_FOUND AND NOT EXISTS "${CMAKE_FIND_PACKAGE_REDIRECTS_DIR}/lorica-config.cmake")
  # Portus asks for a Lorica package. Answer with the targets that are already defined.
  file(WRITE "${CMAKE_FIND_PACKAGE_REDIRECTS_DIR}/lorica-config.cmake" "")
  file(WRITE "${CMAKE_FIND_PACKAGE_REDIRECTS_DIR}/lorica-config-version.cmake"
    "set(PACKAGE_VERSION 0.1.0)\nset(PACKAGE_VERSION_COMPATIBLE TRUE)\n")
endif()
set(PORTUS_BUILD_TESTS OFF)
set(PORTUS_BUILD_EXAMPLES OFF)
set(PORTUS_BUILD_FUZZERS OFF)
set(PORTUS_BUILD_WEB OFF)
set(PORTUS_WITH_POSTGRES OFF)
FetchContent_Declare(portus
  GIT_REPOSITORY https://github.com/LUDIARS/Portus.git
  GIT_TAG 92c41857252d036e1107e96edb7fd30f553a9fd5
  GIT_SUBMODULES ""
  SOURCE_SUBDIR cpp)
FetchContent_MakeAvailable(portus)

set(CELERITAS_BUILD_TESTS OFF)
set(CELERITAS_BUILD_BENCH OFF)
set(CELERITAS_BUILD_FUZZERS OFF)
FetchContent_Declare(celeritas
  GIT_REPOSITORY https://github.com/LUDIARS/Celeritas.git
  GIT_TAG e59ac62f2c1635d1f325eebc95b90a10e45600d0
  GIT_SUBMODULES "")
FetchContent_MakeAvailable(celeritas)
