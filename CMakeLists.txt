cmake_minimum_required(VERSION 4.4)
project(SysTempMonitoringPort C)

set(CMAKE_C_STANDARD 11)

add_executable(SysTempMonitoringPort main.c
        systemp.c
        buf_init.c
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(HIDAPI REQUIRED IMPORTED_TARGET hidapi-hidraw)

target_link_libraries(SysTempMonitoringPort PRIVATE PkgConfig::HIDAPI)
target_link_libraries(SysTempMonitoringPort PRIVATE dl)