cmake_minimum_required(VERSION 3.20)
project(assign2 C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(server
        server.c
        net_utils.c
        shell_utils.c
)

add_executable(client
        client.c
        net_utils.c
)
