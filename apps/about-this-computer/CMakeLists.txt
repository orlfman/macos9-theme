cmake_minimum_required(VERSION 3.22)
project(AboutThisComputer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Concurrent DBus Widgets)
find_package(KF6Config REQUIRED)
find_package(KF6CoreAddons REQUIRED)
find_package(KF6IconThemes REQUIRED)
find_package(KF6WindowSystem REQUIRED)

add_library(about-system-data STATIC systemdata.cpp)
target_include_directories(about-system-data PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(about-system-data PUBLIC Qt6::Core PRIVATE KF6::ConfigCore KF6::CoreAddons)

add_executable(about-this-computer main.cpp aboutwindow.cpp)
target_link_libraries(about-this-computer PRIVATE about-system-data
    Qt6::Concurrent Qt6::DBus Qt6::Widgets KF6::IconThemes KF6::WindowSystem)
qt_add_resources(about-this-computer tux PREFIX "/" FILES tux/sit3-shine.7.gif)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(about-system-data-test tests/systemdata-test.cpp)
    target_link_libraries(about-system-data-test PRIVATE about-system-data Qt6::Test)
    add_test(NAME about-system-data COMMAND about-system-data-test)

    add_executable(about-window-test tests/aboutwindow-test.cpp aboutwindow.cpp)
    target_link_libraries(about-window-test PRIVATE about-system-data Qt6::Test Qt6::Widgets Qt6::Concurrent KF6::IconThemes)
    qt_add_resources(about-window-test tux PREFIX "/" FILES tux/sit3-shine.7.gif)
    add_test(NAME about-window COMMAND about-window-test -platform offscreen)
endif()
