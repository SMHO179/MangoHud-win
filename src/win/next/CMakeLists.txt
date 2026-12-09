cmake_minimum_required(VERSION 3.20)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../../../VERSION" MANGOHUD_VERSION_RAW)
string(STRIP "${MANGOHUD_VERSION_RAW}" MANGOHUD_VERSION)
project(MangoHudNext VERSION ${MANGOHUD_VERSION} LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_definitions(_WIN32_WINNT=0x0602 NTDDI_VERSION=0x06020000)

if(MSVC)
  add_compile_options(/W4 /permissive- /O2)
else()
  add_compile_options(-Wall -Wextra -Wpedantic -O2 -fno-exceptions -fno-rtti)
  add_link_options(-static-libgcc -static-libstdc++)
endif()

add_library(mh_core STATIC
  src/mh_config.cpp
  src/mh_metrics.cpp
  src/mh_runtime.cpp
  src/mh_hook.cpp
  src/mh_present.cpp
  src/mh_d3d11.cpp
  src/mh_dxgi.cpp
  src/mh_overlay.cpp
  src/mh_font.cpp
  src/mh_gl.cpp
  src/mh_gdi_overlay.cpp
  src/mh_vulkan.cpp
  src/mh_gpu_metrics.cpp
)
target_include_directories(mh_core PUBLIC include)
target_link_libraries(mh_core PUBLIC kernel32 user32 gdi32 opengl32 d3dcompiler_47)

set(MH_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/bin")
add_library(mangohud SHARED src/mh_dll.cpp)
target_link_libraries(mangohud PRIVATE mh_core)
set_target_properties(mangohud PROPERTIES
  PREFIX "" SUFFIX ".dll"
  RUNTIME_OUTPUT_DIRECTORY "${MH_OUTPUT_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_DEBUG "${MH_OUTPUT_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_RELEASE "${MH_OUTPUT_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${MH_OUTPUT_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${MH_OUTPUT_DIR}"
)
install(TARGETS mangohud RUNTIME DESTINATION bin)
install(FILES mangohud.conf.example DESTINATION bin)

# Lightweight self-contained installer (no external runtime dependencies).
set(MH_INSTALLER_DLL "${MH_OUTPUT_DIR}/mangohud.dll")
set(MH_INSTALLER_CONFIG "${CMAKE_CURRENT_SOURCE_DIR}/mangohud.conf.example")
set(MH_INSTALLER_DOC "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
if(MSVC)
  configure_file(installer/installer-msvc.rc.in "${CMAKE_CURRENT_BINARY_DIR}/installer.rc" @ONLY)
else()
  configure_file(installer/installer.rc.in "${CMAKE_CURRENT_BINARY_DIR}/installer.rc" @ONLY)
endif()
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/installer.rc" PROPERTIES
  OBJECT_DEPENDS "${MH_INSTALLER_DLL}")
add_executable(mangohud_installer installer/installer.cpp "${CMAKE_CURRENT_BINARY_DIR}/installer.rc")
target_link_libraries(mangohud_installer PRIVATE advapi32 shell32)
if(NOT MSVC)
  target_link_options(mangohud_installer PRIVATE -municode)
endif()
target_compile_definitions(mangohud_installer PRIVATE MH_VERSION=L"${PROJECT_VERSION}")
add_dependencies(mangohud_installer mangohud)
set_target_properties(mangohud_installer PROPERTIES
  OUTPUT_NAME "mangohud-installer"
  RUNTIME_OUTPUT_DIRECTORY "${MH_OUTPUT_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_DEBUG "${MH_OUTPUT_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_RELEASE "${MH_OUTPUT_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${MH_OUTPUT_DIR}"
  RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${MH_OUTPUT_DIR}"
)
install(TARGETS mangohud_installer RUNTIME DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
  add_executable(mh_tests tests/mh_tests.cpp)
  target_link_libraries(mh_tests PRIVATE mh_core)
  add_test(NAME mh_tests COMMAND mh_tests)

  add_executable(mh_d3d11_runtime_test tests/mh_d3d11_runtime_test.cpp)
  target_link_libraries(mh_d3d11_runtime_test PRIVATE mh_core d3d11 dxgi)
  add_test(NAME mh_d3d11_runtime_test COMMAND mh_d3d11_runtime_test)

  add_executable(mh_d3d12_runtime_test tests/mh_d3d12_runtime_test.cpp)
  target_link_libraries(mh_d3d12_runtime_test PRIVATE mh_core d3d12 dxgi)
  add_test(NAME mh_d3d12_runtime_test COMMAND mh_d3d12_runtime_test)

  add_executable(mh_gl_runtime_test tests/mh_gl_runtime_test.cpp)
  target_link_libraries(mh_gl_runtime_test PRIVATE mh_core opengl32)
  add_test(NAME mh_gl_runtime_test COMMAND mh_gl_runtime_test)

  add_library(vk_stub SHARED tests/vk_stub.cpp)
  set_target_properties(vk_stub PROPERTIES PREFIX "" SUFFIX ".dll")

  add_executable(mh_backend_runtime_test tests/mh_backend_runtime_test.cpp)
  target_link_libraries(mh_backend_runtime_test PRIVATE mh_core)
  add_dependencies(mh_backend_runtime_test vk_stub)
  add_test(NAME mh_backend_runtime_test COMMAND mh_backend_runtime_test)

  add_executable(mh_bench tests/mh_bench.cpp)
  target_link_libraries(mh_bench PRIVATE mh_core)
  add_test(NAME mh_bench COMMAND mh_bench)
endif()
