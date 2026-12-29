# Compute apps
add_subdirectory(vector_ops)
add_subdirectory(mmul)
add_subdirectory(softmax)

# Render apps
if(WINDOW_BACKEND STREQUAL "ANDROID")
  add_subdirectory(android_triangle)
else()
  add_subdirectory(shadertoy)
  add_subdirectory(skybox)
  add_subdirectory(teapot)
  add_subdirectory(gltf_scene)
  add_subdirectory(rotate_cube)
endif()
