cmake_minimum_required(VERSION 3.16)

project(based_connect C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(based-connect
        main.c
        based.c
        bluetooth.c
        util.c
        log.c
)

target_compile_options(based-connect PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -g
)

target_link_libraries(based-connect PRIVATE bluetooth)

