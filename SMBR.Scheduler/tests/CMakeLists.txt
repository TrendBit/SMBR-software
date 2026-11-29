cmake_minimum_required(VERSION 3.20)
project(SchedulerTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
enable_testing()
find_package(Threads REQUIRED)
set(SMBR_INSTALL_HOME unused)
get_filename_component(SMBR_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
add_subdirectory("${SMBR_SOURCE_ROOT}/SMBR" SMBR)
add_subdirectory("${SMBR_SOURCE_ROOT}/SMBR.Scheduler" SMBR.Scheduler)
add_subdirectory("${SMBR_SOURCE_ROOT}/SMBR.Virtual" SMBR.Virtual)

add_executable(scheduler-variables-test VariablesTest.cpp)
target_link_libraries(scheduler-variables-test PRIVATE SMBR.Scheduler Threads::Threads)
target_include_directories(scheduler-variables-test PRIVATE ../src)
add_test(NAME scheduler-variables COMMAND scheduler-variables-test)

add_executable(scheduler-strings-test StringsTest.cpp)
target_link_libraries(scheduler-strings-test PRIVATE SMBR.Scheduler Threads::Threads)
target_include_directories(scheduler-strings-test PRIVATE ../src)
add_test(NAME scheduler-strings COMMAND scheduler-strings-test)

add_executable(scheduler-events-test EventsTest.cpp)
target_link_libraries(scheduler-events-test PRIVATE SMBR.Scheduler SMBR.Virtual Threads::Threads)
add_test(NAME scheduler-events COMMAND scheduler-events-test
    "${SMBR_SOURCE_ROOT}/SMBR.Scheduler/recipes/example/events.recipe")
set_tests_properties(scheduler-events PROPERTIES TIMEOUT 20)

add_executable(scheduler-status-test StatusTest.cpp)
target_link_libraries(scheduler-status-test PRIVATE SMBR.Scheduler Threads::Threads)
add_test(NAME scheduler-status COMMAND scheduler-status-test)
set_tests_properties(scheduler-status PROPERTIES TIMEOUT 20)

option(SMBR_TEST_REST "Test the REST interface and C++ API client" ON)
if(SMBR_TEST_REST)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_subdirectory("${SMBR_SOURCE_ROOT}/SMBR.REST" SMBR.REST)
    add_executable(scheduler-rest-fixture RestFixture.cpp)
    target_include_directories(scheduler-rest-fixture PRIVATE "${SMBR_SOURCE_ROOT}/SMBR.REST/src")
    target_link_libraries(scheduler-rest-fixture PRIVATE SMBR.REST Threads::Threads)
    add_test(NAME scheduler-rest-variables
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_rest_variables.py" "$<TARGET_FILE:scheduler-rest-fixture>")
    set_tests_properties(scheduler-rest-variables PROPERTIES TIMEOUT 45)
endif()
