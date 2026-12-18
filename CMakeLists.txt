cmake_minimum_required(VERSION 3.21)
project(ColorCherryPick VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(CCP_BUILD_APP "Build the Qt Quick application" ON)
option(CCP_BUILD_TESTS "Build tests" ON)

if(MSVC)
  add_compile_options(/W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

if(CCP_BUILD_TESTS)
  enable_testing()
endif()

# core/ must stay free of Qt so it is testable and reusable headless.
add_subdirectory(core)
add_subdirectory(backend)

if(CCP_BUILD_APP)
  add_subdirectory(app)
  add_subdirectory(tools) # the udev rule generator reads the user's model files, so it needs the app library
endif()

if(CCP_BUILD_TESTS)
  add_subdirectory(tests)
endif()
