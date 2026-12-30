file(GLOB_RECURSE shader_files CONFIGURE_DEPENDS
  RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/vulkgraph/*.slang"
)

install(DIRECTORY vulkgraph
  DESTINATION "${CMAKE_INSTALL_DATADIR}/vulkgraph/shaders/slang"
  FILES_MATCHING PATTERN "*.slang"
)
