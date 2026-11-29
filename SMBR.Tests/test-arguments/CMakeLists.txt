cmake_minimum_required(VERSION 3.20)
project(test-arguments LANGUAGES CXX)

# Support both the main project and a standalone build of this test runner.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(SMBR_INSTALL_HOME filesystem/home/reactor)
    get_filename_component(SMBR_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
    add_subdirectory("${SMBR_SOURCE_ROOT}/SMBR" SMBR)
    add_subdirectory("${SMBR_SOURCE_ROOT}/SMBR.Report" SMBR.Report)
    add_subdirectory("${SMBR_SOURCE_ROOT}/SMBR.Scheduler" SMBR.Scheduler)
    add_subdirectory("${SMBR_SOURCE_ROOT}/SMBR.Virtual" SMBR.Virtual)
endif()

find_package(Threads REQUIRED)
add_executable(test-arguments src/test-arguments.cpp)
target_compile_features(test-arguments PRIVATE cxx_std_17)
set_target_properties(test-arguments PROPERTIES CXX_EXTENSIONS OFF)
target_link_libraries(test-arguments PRIVATE SMBR.Scheduler SMBR.Virtual SMBR.Report Threads::Threads)

install(TARGETS test-arguments RUNTIME DESTINATION ${SMBR_INSTALL_HOME}/tests)
install(FILES recipes/print_n_times.recipe DESTINATION ${SMBR_INSTALL_HOME}/tests/recipes)
