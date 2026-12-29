# Find and configure all external dependencies

set(vulkgraph_build_shared_libs "${BUILD_SHARED_LIBS}")
set(BUILD_SHARED_LIBS OFF)

add_subdirectory(3rdparty/Vulkan-Headers EXCLUDE_FROM_ALL)
find_package(Vulkan REQUIRED COMPONENTS ${VULKGRAPH_PLATFORM_VULKAN_COMPONENTS})

set(SHADERC_GLSLANG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/glslang")
set(SHADERC_SPIRV_HEADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/SPIRV-Headers")
set(SHADERC_SPIRV_TOOLS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/SPIRV-Tools")
set(SHADERC_SKIP_TESTS ON)
set(SHADERC_SKIP_EXAMPLES ON)
set(SHADERC_SKIP_EXECUTABLES ON)
set(SHADERC_SKIP_COPYRIGHT_CHECK ON)
set(SPIRV_SKIP_EXECUTABLES ON)
set(SHADERC_ENABLE_SHARED_CRT ON)
add_subdirectory(3rdparty/shaderc EXCLUDE_FROM_ALL)
find_package(Threads REQUIRED)
target_link_libraries(shaderc_combined INTERFACE Threads::Threads)
target_include_directories(shaderc_combined SYSTEM INTERFACE
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/shaderc/libshaderc/include>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)

set(SPIRV_REFLECT_EXECUTABLE OFF)
set(SPIRV_REFLECT_STATIC_LIB ON)
set(SPIRV_REFLECT_INSTALL OFF)
add_subdirectory(3rdparty/SPIRV-Reflect EXCLUDE_FROM_ALL)
set_target_properties(spirv-reflect-static PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  PUBLIC_HEADER ""
  INTERFACE_INCLUDE_DIRECTORIES
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/SPIRV-Reflect>"
)

set(HAS_SLANG FALSE)
if(ENABLE_SLANG)
  get_filename_component(vulkan_library_dir "${Vulkan_LIBRARY}" DIRECTORY)
  find_package(slang CONFIG QUIET
    HINTS "${vulkan_library_dir}/cmake/slang"
  )
  if(TARGET slang::slang)
    set(HAS_SLANG TRUE)
    message(STATUS "Slang support enabled")
  else()
    message(STATUS "Slang support disabled: Slang package not found")
  endif()
endif()

if(WINDOW_BACKEND STREQUAL "GLFW")
  find_package(glfw3 CONFIG REQUIRED)
  set(VULKGRAPH_WINDOW_LIBRARY glfw)
  set(VULKGRAPH_IMGUI_PLATFORM_BACKEND imgui_impl_glfw)
  set(VULKGRAPH_WINDOW_BACKEND_VERSION "${glfw3_VERSION}")

elseif(WINDOW_BACKEND STREQUAL "SDL3")
  find_package(SDL3 CONFIG REQUIRED)
  set(VULKGRAPH_WINDOW_LIBRARY SDL3::SDL3)
  set(VULKGRAPH_IMGUI_PLATFORM_BACKEND imgui_impl_sdl3)
  set(VULKGRAPH_WINDOW_BACKEND_VERSION "${SDL3_VERSION}")

elseif(WINDOW_BACKEND STREQUAL "ANDROID")
  set(VULKGRAPH_WINDOW_LIBRARY android)
  set(VULKGRAPH_IMGUI_PLATFORM_BACKEND imgui_impl_android)

endif()

add_subdirectory(3rdparty/glm EXCLUDE_FROM_ALL)
add_subdirectory(3rdparty/tinyobjloader EXCLUDE_FROM_ALL)
add_library(tinygltf OBJECT 3rdparty/tinygltf/tiny_gltf_v3.c)
target_compile_features(tinygltf PRIVATE c_std_11)
target_compile_definitions(tinygltf PRIVATE TINYGLTF3_ENABLE_FS)
target_include_directories(tinygltf SYSTEM INTERFACE
  "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/tinygltf"
)
set_target_properties(tinygltf PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_subdirectory(3rdparty/spdlog EXCLUDE_FROM_ALL)
add_subdirectory(3rdparty/tomlplusplus EXCLUDE_FROM_ALL)
add_subdirectory(3rdparty/ImGuizmo EXCLUDE_FROM_ALL)

add_library(imgui STATIC
  3rdparty/imgui/imgui.cpp
  3rdparty/imgui/imgui_draw.cpp
  3rdparty/imgui/imgui_tables.cpp
  3rdparty/imgui/imgui_widgets.cpp
  3rdparty/imgui/imgui_demo.cpp
  3rdparty/imgui/backends/${VULKGRAPH_IMGUI_PLATFORM_BACKEND}.cpp
  3rdparty/imgui/backends/imgui_impl_vulkan.cpp
)
set_target_properties(imgui PROPERTIES
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/3rdparty/imgui"
)
target_include_directories(imgui PUBLIC
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/imgui>"
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/imgui/backends>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/vulkgraph/thirdparty/imgui>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/vulkgraph/thirdparty/imgui/backends>"
)
target_link_libraries(imgui PRIVATE ${VULKGRAPH_WINDOW_LIBRARY} Vulkan::Vulkan)

add_library(ImGuiColorTextEdit STATIC 3rdparty/ImGuiColorTextEdit/TextEditor.cpp)
set_target_properties(ImGuiColorTextEdit PROPERTIES
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/3rdparty/ImGuiColorTextEdit"
)
target_include_directories(ImGuiColorTextEdit PUBLIC
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/ImGuiColorTextEdit>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/vulkgraph/thirdparty/ImGuiColorTextEdit>"
)
target_link_libraries(ImGuiColorTextEdit PUBLIC imgui)

add_library(stb INTERFACE)
target_include_directories(stb INTERFACE
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/stb>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/vulkgraph/thirdparty/stb>"
)

set_property(TARGET imguizmo PROPERTY INTERFACE_INCLUDE_DIRECTORIES
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/ImGuizmo/src>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/vulkgraph/thirdparty/ImGuizmo>"
)
target_include_directories(tomlplusplus_tomlplusplus INTERFACE
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)
target_link_libraries(imguizmo PUBLIC imgui)

set(BUILD_SHARED_LIBS "${vulkgraph_build_shared_libs}")
unset(vulkgraph_build_shared_libs)
