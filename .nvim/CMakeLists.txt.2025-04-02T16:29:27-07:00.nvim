cmake_minimum_required(VERSION 3.10)
project(GroupChatApp C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wextra -pthread")

include_directories(include)

add_executable(server src/server.c)
add_executable(client src/client.c)

install(TARGETS server client RUNTIME DESTINATION bin)
