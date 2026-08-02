# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file LICENSE.rst or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION ${CMAKE_VERSION}) # this file comes with cmake

# If CMAKE_DISABLE_SOURCE_CHANGES is set to true and the source directory is an
# existing directory in our source tree, calling file(MAKE_DIRECTORY) on it
# would cause a fatal error, even though it would be a no-op.
if(NOT EXISTS "D:/esp/v6.0.2/esp-idf/components/ulp/cmake")
  file(MAKE_DIRECTORY "D:/esp/v6.0.2/esp-idf/components/ulp/cmake")
endif()
file(MAKE_DIRECTORY
  "D:/esp/simcom/build/esp-idf/ulp_iot/ulp_ulp_iot"
  "D:/esp/simcom/build/esp-idf/ulp_iot/ulp_ulp_iot-prefix"
  "D:/esp/simcom/build/esp-idf/ulp_iot/ulp_ulp_iot-prefix/tmp"
  "D:/esp/simcom/build/esp-idf/ulp_iot/ulp_ulp_iot-prefix/src/ulp_ulp_iot-stamp"
  "D:/esp/simcom/build/esp-idf/ulp_iot/ulp_ulp_iot-prefix/src"
  "D:/esp/simcom/build/esp-idf/ulp_iot/ulp_ulp_iot-prefix/src/ulp_ulp_iot-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "D:/esp/simcom/build/esp-idf/ulp_iot/ulp_ulp_iot-prefix/src/ulp_ulp_iot-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "D:/esp/simcom/build/esp-idf/ulp_iot/ulp_ulp_iot-prefix/src/ulp_ulp_iot-stamp${cfgdir}") # cfgdir has leading slash
endif()
