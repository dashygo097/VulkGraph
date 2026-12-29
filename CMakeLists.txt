cmake_minimum_required(VERSION 3.24)
project(VulkGraph VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Add cmake module path
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include("${CMAKE_CURRENT_BINARY_DIR}/config.cmake" OPTIONAL)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/config.cmake")
include(Platform)
include(GNUInstallDirs)
include(Helpers)
include(VulkGraphApp)
include(CompilerSetup)
include(SourceCollections)
include(Dependencies)
include(LibraryTargets)
add_subdirectory(shaders)
include(Stastics)

if(ENABLE_TOOLING)
  enable_testing()
  add_subdirectory(tools)
endif()

if(ENABLE_SAMPLES)
  add_subdirectory(samples)
endif()
