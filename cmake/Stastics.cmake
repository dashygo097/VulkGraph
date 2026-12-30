# stastics

print_info("  ✓ Vulkan: ${Vulkan_INCLUDE_DIRS}\n" "90")

if(TARGET Vulkan::MoltenVK)
  print_info("  ✓ MoltenVK: ${Vulkan_MoltenVK_LIBRARY}\n" "90")
endif()

print_info("  ✓ ${WINDOW_BACKEND}: ${VULKGRAPH_WINDOW_BACKEND_VERSION}\n" "90")

make_paths_relative(REL_HEADER_FILES VULKGRAPH_HEADERS)
make_paths_relative(REL_SOURCE_FILES VULKGRAPH_SOURCES)

make_preview_string(REL_HEADER_FILES 3)
print_info("  -- Header files: ${PREVIOUS_SCOPE_VAR}\n" "94")
make_preview_string(REL_SOURCE_FILES 3)
print_info("  -- Source files: ${PREVIOUS_SCOPE_VAR}\n" "96")

get_directory_property(builtin_shaders
  DIRECTORY "${PROJECT_SOURCE_DIR}/shaders/builtin" DEFINITION shader_files
)
get_directory_property(glsl_shaders
  DIRECTORY "${PROJECT_SOURCE_DIR}/shaders/glsl" DEFINITION shader_files
)
get_directory_property(slang_shaders
  DIRECTORY "${PROJECT_SOURCE_DIR}/shaders/slang" DEFINITION shader_files
)

list(LENGTH builtin_shaders builtin_shader_count)
list(LENGTH glsl_shaders glsl_shader_count)
list(LENGTH slang_shaders slang_shader_count)

print_info("  -- Shader files: Built-in ${builtin_shader_count}, GLSL ${glsl_shader_count}, Slang ${slang_shader_count}\n" "95")
