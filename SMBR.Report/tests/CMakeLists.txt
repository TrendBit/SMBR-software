cmake_minimum_required(VERSION 3.20)
project(ReportTests LANGUAGES CXX)

enable_testing()
get_filename_component(SMBR_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
add_subdirectory("${SMBR_SOURCE_ROOT}/SMBR" SMBR)
add_subdirectory("${SMBR_SOURCE_ROOT}/SMBR.Report" SMBR.Report)
add_subdirectory("${SMBR_SOURCE_ROOT}/SMBR.Virtual" SMBR.Virtual)

add_executable(system-report-test SystemReportTest.cpp)
target_link_libraries(system-report-test PRIVATE SMBR.Report SMBR.Virtual)
add_test(NAME system-report COMMAND system-report-test)

add_executable(journal-report-channel-test JournalReportChannelTest.cpp)
target_link_libraries(journal-report-channel-test PRIVATE SMBR.Report)
add_test(NAME journal-report-channel COMMAND journal-report-channel-test)

add_executable(console-report-channel-test ConsoleReportChannelTest.cpp)
target_link_libraries(console-report-channel-test PRIVATE SMBR.Report)
add_test(NAME console-report-channel COMMAND console-report-channel-test)

set_tests_properties(system-report journal-report-channel console-report-channel PROPERTIES TIMEOUT 20)
