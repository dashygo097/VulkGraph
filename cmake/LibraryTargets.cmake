# vulkgraph
add_library(vulkgraph ${VULKGRAPH_SOURCES} ${VULKGRAPH_HEADERS})
add_library(vulkgraph::vulkgraph ALIAS vulkgraph)
target_compile_features(vulkgraph PUBLIC cxx_std_17)

target_precompile_headers(vulkgraph PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/include/vulkgraph/pch.hh>
)

target_include_directories(vulkgraph
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  PRIVATE
    "${PROJECT_BINARY_DIR}"
)

if(WINDOW_BACKEND STREQUAL "SDL3" AND TARGET SDL3::Headers)
  target_include_directories(vulkgraph SYSTEM PUBLIC
    "$<TARGET_PROPERTY:SDL3::Headers,INTERFACE_INCLUDE_DIRECTORIES>"
  )
endif()

target_link_libraries(vulkgraph
  PUBLIC
    "$<BUILD_INTERFACE:Vulkan::Headers>"
    "$<BUILD_INTERFACE:tinygltf>"
    ${VULKGRAPH_WINDOW_LIBRARY}
    ${VULKGRAPH_PLATFORM_LINK_LIBRARIES}
    Vulkan::Vulkan
    shaderc_combined
    spirv-reflect-static
    glm::glm-header-only
    tinyobjloader
    stb
    tomlplusplus::tomlplusplus
    spdlog::spdlog
    ImGuiColorTextEdit
    imguizmo
    imgui
)
target_compile_definitions(vulkgraph PUBLIC VULKGRAPH_WINDOW_BACKEND_${WINDOW_BACKEND}=1)

if(HAS_SLANG)
  target_link_libraries(vulkgraph PUBLIC slang::slang)
  target_compile_definitions(vulkgraph PUBLIC VULKGRAPH_HAS_SLANG=1)
endif()

set_target_properties(vulkgraph PROPERTIES
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lib"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lib"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin"
  WINDOWS_EXPORT_ALL_SYMBOLS ON
)

install(TARGETS
  vulkgraph
  glm-header-only
  tinyobjloader
  stb
  tomlplusplus_tomlplusplus
  spdlog
  imgui
  ImGuiColorTextEdit
  imguizmo
  shaderc_combined
  spirv-reflect-static
  EXPORT vulkgraphTargets
  ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
  LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
  RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)

install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/"
  DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)
install(DIRECTORY
  "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/glm/glm"
  "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/spdlog/include/spdlog"
  "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/tomlplusplus/include/toml++"
  "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/shaderc/libshaderc/include/shaderc"
  DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
  FILES_MATCHING
    PATTERN "*.h" PATTERN "*.hpp" PATTERN "*.inl"
    PATTERN "*.ipp"
)
if(SPDLOG_GENERATE_TWEAKME_H)
  install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/3rdparty/spdlog/include/spdlog/tweakme.h"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/spdlog"
  )
endif()
install(FILES
  "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/tinyobjloader/tiny_obj_loader.h"
  DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)
foreach(dependency imgui ImGuiColorTextEdit stb)
  file(GLOB dependency_headers CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/${dependency}/*.h"
  )
  install(FILES ${dependency_headers}
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/vulkgraph/thirdparty/${dependency}"
  )
endforeach()
install(FILES
  "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/imgui/backends/${VULKGRAPH_IMGUI_PLATFORM_BACKEND}.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/imgui/backends/imgui_impl_vulkan.h"
  DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/vulkgraph/thirdparty/imgui/backends"
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/ImGuizmo/src/"
  DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/vulkgraph/thirdparty/ImGuizmo"
  FILES_MATCHING PATTERN "*.h"
)

foreach(dependency
  glm
  imgui
  ImGuiColorTextEdit
  ImGuizmo
  stb
  tinyobjloader
  tinygltf
  spdlog
  tomlplusplus
  shaderc
  glslang
  SPIRV-Headers
  SPIRV-Tools
)
  file(GLOB dependency_licenses LIST_DIRECTORIES FALSE
    "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/${dependency}/LICENSE*"
    "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/${dependency}/LICENSES/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/${dependency}/copying.txt"
  )
  install(FILES ${dependency_licenses}
    DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/vulkgraph/${dependency}"
  )
endforeach()
install(FILES
  "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/spdlog/include/spdlog/fmt/bundled/fmt.license.rst"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/vulkgraph/spdlog"
)

include(CMakePackageConfigHelpers)
write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/vulkgraphConfigVersion.cmake"
  VERSION "${PROJECT_VERSION}"
  COMPATIBILITY ExactVersion
)
install(EXPORT vulkgraphTargets
  FILE vulkgraphConfig.cmake
  NAMESPACE vulkgraph::
  DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/vulkgraph"
)
install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/vulkgraphConfigVersion.cmake"
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/VulkGraphApp.cmake"
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CompilerSetup.cmake"
  DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/vulkgraph"
)
