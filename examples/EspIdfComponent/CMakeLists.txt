cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Build only the components the project uses, it's faster.
idf_build_set_property(MINIMAL_BUILD ON)

project(es32d26plc_example)
