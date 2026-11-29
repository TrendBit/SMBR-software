cmake_minimum_required(VERSION 3.20)
project(SMBR)

set(CMAKE_CXX_STANDARD 17)

find_package(Threads REQUIRED)

add_library(${PROJECT_NAME}
  src/Exceptions.cpp
  src/ICoreModule.cpp
  src/ISystemModule.cpp
  src/ReportChannels.cpp
  src/IScheduler.cpp
  src/SMBR.cpp
  src/Log.cpp
 )

file(GLOB_RECURSE SMBR_HEADERS "include/*.hpp")

target_include_directories(${PROJECT_NAME}
  PUBLIC include
  PRIVATE src
)

target_link_libraries(${PROJECT_NAME}
  PUBLIC PocoFoundation
  PUBLIC Threads::Threads
)

