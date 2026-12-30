file(GLOB_RECURSE shader_files CONFIGURE_DEPENDS
  RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/vulkgraph/*.glsl"
)
set(glsl_sources "")
foreach(shader IN LISTS shader_files)
  set(shader_file "${CMAKE_CURRENT_SOURCE_DIR}/${shader}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${shader_file}")
  file(READ "${shader_file}" shader_source)
  string(APPEND glsl_sources
    "    {\"${shader}\", R\"vulkgraph(${shader_source})vulkgraph\"},\n"
  )
endforeach()

file(CONFIGURE
  OUTPUT "${PROJECT_BINARY_DIR}/shaders/library.hh"
  CONTENT [=[
#pragma once

#include <string_view>
#include <utility>

namespace vulkgraph::shaders {

inline constexpr std::pair<std::string_view, std::string_view> glslLibrary[] = {
@glsl_sources@};

} // namespace vulkgraph::shaders
]=]
  @ONLY
)

install(DIRECTORY vulkgraph
  DESTINATION "${CMAKE_INSTALL_DATADIR}/vulkgraph/shaders/glsl"
  FILES_MATCHING PATTERN "*.glsl"
)
