cmake_minimum_required(VERSION 3.16)
project(ElevatorControlSystem VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -pedantic)

find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_executable(elevator_sim
    src/main.cpp
)

target_include_directories(elevator_sim PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(elevator_sim PRIVATE
    Threads::Threads
    SQLite::SQLite3
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)
