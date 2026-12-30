cmake_minimum_required(VERSION 3.24)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
project(controller CXX C)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
include(FetchContent)
FetchContent_Declare(minhook GIT_REPOSITORY https://github.com/TsudaKageyu/minhook GIT_TAG v1.3.4)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui GIT_TAG v1.91.9b)
FetchContent_MakeAvailable(minhook imgui)
add_library(controller SHARED src/main.cpp src/menu.cpp src/game.cpp src/lyrics.cpp src/shader.cpp
  ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(controller PRIVATE ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_include_directories(controller PRIVATE "$ENV{JAVA_HOME}/include" "$ENV{JAVA_HOME}/include/win32")
target_compile_definitions(controller PRIVATE IMGUI_IMPL_WIN32_DISABLE_GAMEPAD)
target_link_libraries(controller PRIVATE minhook opengl32 windowsapp)
set_target_properties(controller PROPERTIES OUTPUT_NAME controller_core)
# The DLL is packed inside Controller.exe as a resource.
file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/payload_$<CONFIG>.rc
     CONTENT "1 RCDATA \"$<TARGET_FILE:controller>\"\n")
add_executable(injector src/injector.cpp src/app.rc ${CMAKE_BINARY_DIR}/payload_$<CONFIG>.rc)
add_dependencies(injector controller)
set_target_properties(injector PROPERTIES OUTPUT_NAME Controller)
target_link_libraries(injector PRIVATE user32)
