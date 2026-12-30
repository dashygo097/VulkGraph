file(GLOB shader_files CONFIGURE_DEPENDS
  RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/*.vert"
  "${CMAKE_CURRENT_SOURCE_DIR}/*.frag"
)

foreach(shader IN LISTS shader_files)
  set(shader_file "${CMAKE_CURRENT_SOURCE_DIR}/${shader}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${shader_file}")
  file(READ "${shader_file}" shader_source)
  string(MAKE_C_IDENTIFIER "${shader}" shader_symbol)

  file(CONFIGURE
    OUTPUT "${PROJECT_BINARY_DIR}/shaders/${shader}.hh"
    CONTENT [=[
#pragma once

namespace vulkgraph::shaders {

inline constexpr char @shader_symbol@[] = R"vulkgraph(@shader_source@)vulkgraph";

} // namespace vulkgraph::shaders
]=]
    @ONLY
  )
endforeach()
