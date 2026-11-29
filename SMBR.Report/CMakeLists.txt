cmake_minimum_required(VERSION 3.20)
project(SMBR.Report LANGUAGES CXX)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)

add_library(SMBR.Report
    src/ConsoleReportChannel.cpp
    src/JournalReportChannel.cpp
)
target_compile_features(SMBR.Report PUBLIC cxx_std_17)
target_include_directories(SMBR.Report PUBLIC include)
target_link_libraries(SMBR.Report
    PUBLIC SMBR
    PRIVATE PkgConfig::SYSTEMD
)
