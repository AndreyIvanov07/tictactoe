cmake_minimum_required(VERSION 3.21)
project(TicTacToe VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network)
qt_standard_project_setup()

add_library(game STATIC src/game.cpp src/window.cpp src/window.ui src/cell.h src/network.cpp)
target_include_directories(game PUBLIC src)
target_link_libraries(game PUBLIC Qt6::Widgets Qt6::Network)
qt_add_resources(game files PREFIX "/" BASE src FILES src/style.qss src/config.example.ini)

qt_add_executable(TicTacToe WIN32 MACOSX_BUNDLE src/main.cpp)
target_link_libraries(TicTacToe PRIVATE game)
set_target_properties(TicTacToe PROPERTIES MACOSX_BUNDLE_GUI_IDENTIFIER ru.spbu.tictactoe)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(game_tests tests/tests.cpp)
    target_link_libraries(game_tests PRIVATE game Qt6::Test)
    add_test(NAME game_tests COMMAND game_tests -platform offscreen)
endif()
