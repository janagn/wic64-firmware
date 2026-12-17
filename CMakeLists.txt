cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
include(version.cmake)
set(EXTRA_COMPONENT_DIRS "components" "wic64")
project(wic64)

# Fit the stock 1 MiB OTA slots without changing the partition table or
# the optimization of the user-port timing code.
foreach(component lwip wpa_supplicant)
    idf_component_get_property(lib ${component} COMPONENT_LIB)
    target_compile_options(${lib} PRIVATE -Os)
endforeach()
foreach(lib mbedtls mbedx509 mbedcrypto)
    target_compile_options(${lib} PRIVATE -Os)
endforeach()
