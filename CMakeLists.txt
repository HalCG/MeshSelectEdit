cmake_minimum_required(VERSION 3.16)
project(MeshSelectEdit LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# --- GLFW ---
FetchContent_Declare(
  glfw
  GIT_REPOSITORY https://github.com/glfw/glfw.git
  GIT_TAG 3.4
)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

# --- Dear ImGui ---
FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.91.0
)
FetchContent_GetProperties(imgui)
if (NOT imgui_POPULATED)
  FetchContent_Populate(imgui)
endif()

set(IMGUI_DIR ${imgui_SOURCE_DIR})
add_library(imgui_lib STATIC
  ${IMGUI_DIR}/imgui.cpp
  ${IMGUI_DIR}/imgui_draw.cpp
  ${IMGUI_DIR}/imgui_tables.cpp
  ${IMGUI_DIR}/imgui_widgets.cpp
  ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
  ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui_lib PUBLIC
  ${IMGUI_DIR}
  ${IMGUI_DIR}/backends
)
target_link_libraries(imgui_lib PUBLIC glfw)
# App uses glad; tell ImGui backend not to embed imgl3w
target_compile_definitions(imgui_lib PUBLIC IMGUI_IMPL_OPENGL_LOADER_CUSTOM)
target_include_directories(imgui_lib PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/include
)
if (MSVC)
  target_compile_options(imgui_lib PRIVATE /FIglad/glad.h)
else()
  target_compile_options(imgui_lib PRIVATE -include glad/glad.h)
endif()


add_executable(MeshSelectEdit
  src/main.cpp
  src/app/Application.cpp
  src/mesh/TriMesh.cpp
  src/render/Camera.cpp
  src/render/GlUtils.cpp
  src/render/MeshRenderer.cpp
  src/render/MeasureRenderer.cpp
  src/render/IdPicker.cpp
  src/select/SelectTools.cpp
  src/edit/ClipByLoop.cpp
  src/measure/Measure.cpp
  third_party/glad/src/glad.c
)

target_include_directories(MeshSelectEdit PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/include
  ${IMGUI_DIR}
  ${IMGUI_DIR}/backends
)

target_link_libraries(MeshSelectEdit PRIVATE imgui_lib glfw)

if (WIN32)
  target_link_libraries(MeshSelectEdit PRIVATE opengl32)
elseif (APPLE)
  find_library(COCOA_FRAMEWORK Cocoa)
  find_library(IOKIT_FRAMEWORK IOKit)
  find_library(COREVIDEO_FRAMEWORK CoreVideo)
  target_link_libraries(MeshSelectEdit PRIVATE ${COCOA_FRAMEWORK} ${IOKIT_FRAMEWORK} ${COREVIDEO_FRAMEWORK})
else()
  find_package(OpenGL REQUIRED)
  target_link_libraries(MeshSelectEdit PRIVATE OpenGL::GL)
endif()

# Copy assets next to binary
add_custom_command(TARGET MeshSelectEdit POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:MeshSelectEdit>/assets
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_CURRENT_SOURCE_DIR}/assets
          $<TARGET_FILE_DIR:MeshSelectEdit>/assets
)
