cmake_minimum_required(VERSION 3.22)
project(flightdeck_linux VERSION 0.2.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra)

option(FLIGHTDECK_ROS "Build ROS 2 input and MCAP recording. Without it, only MAVLink and the demo work." ON)

find_package(Threads REQUIRED)
find_path(TOMLPLUSPLUS_INCLUDE toml++/toml.hpp REQUIRED)  # libtomlplusplus-dev, used header-only
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 Quick3D)
qt_standard_project_setup()

# ../core is shared with the iPhone app. Nothing in this library uses Qt or ROS.
set(core ${CMAKE_CURRENT_SOURCE_DIR}/../core)
add_library(flightdeck_core STATIC
  ${core}/dataset.cpp ${core}/analysis.cpp ${core}/comparison.cpp ${core}/mavlink.cpp ${core}/ulog.cpp ${core}/recording.cpp ${core}/flightdeck.cpp
  src/topics.cpp src/demo.cpp src/listener.cpp src/project.cpp)
target_include_directories(flightdeck_core SYSTEM PRIVATE ${TOMLPLUSPLUS_INCLUDE})
target_include_directories(flightdeck_core PUBLIC ${core} src)
target_link_libraries(flightdeck_core PUBLIC Threads::Threads)

qt_add_executable(flightdeck src/main.cpp src/remote.hpp src/remote.cpp)
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(flightdeck
  URI FlightDeck
  VERSION 1.0
  RESOURCE_PREFIX /qt/qml
  SOURCES src/session.hpp src/session.cpp src/items.hpp src/items.cpp src/updater.hpp src/updater.cpp
  QML_FILES qml/Theme.qml qml/Main.qml qml/Sidebar.qml qml/StatusBar.qml qml/FlightPage.qml
            qml/Scene.qml qml/Signals.qml qml/Timeline.qml qml/ComparePage.qml qml/Welcome.qml
            qml/Btn.qml qml/Choice.qml qml/Mono.qml
  RESOURCES packaging/flightdeck.svg)
target_include_directories(flightdeck PRIVATE src)
target_compile_definitions(flightdeck PRIVATE FLIGHTDECK_VERSION="${PROJECT_VERSION}")
target_link_libraries(flightdeck PRIVATE flightdeck_core
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Quick3D)

if(FLIGHTDECK_ROS)
  find_package(ament_cmake QUIET)
  if(NOT ament_cmake_FOUND)
    message(FATAL_ERROR "ROS 2 was not found. Source its setup file and your px4_msgs workspace first, "
                        "or configure with -DFLIGHTDECK_ROS=OFF for MAVLink only.")
  endif()
  set(ros_packages rclcpp rosbag2_cpp px4_msgs nav_msgs geometry_msgs sensor_msgs std_msgs visualization_msgs)
  foreach(package ${ros_packages})
    find_package(${package} REQUIRED)
  endforeach()

  add_library(flightdeck_ros STATIC src/ros_io.cpp)
  target_link_libraries(flightdeck_ros PUBLIC flightdeck_core)
  ament_target_dependencies(flightdeck_ros PUBLIC ${ros_packages})
  target_link_libraries(flightdeck PRIVATE flightdeck_ros)
  target_compile_definitions(flightdeck PRIVATE FLIGHTDECK_ROS)

  add_executable(demo_publisher src/demo_publisher.cpp)
  target_link_libraries(demo_publisher flightdeck_core)
  ament_target_dependencies(demo_publisher ${ros_packages})
  # Lets `ros2 run flightdeck_linux flightdeck` find both programs.
  install(TARGETS flightdeck demo_publisher DESTINATION lib/${PROJECT_NAME})
else()
  install(TARGETS flightdeck DESTINATION bin)
  install(FILES packaging/flightdeck.desktop DESTINATION share/applications)
  install(FILES packaging/flightdeck.svg DESTINATION share/icons/hicolor/scalable/apps)
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(test_core tests/test_core.cpp)
  target_link_libraries(test_core flightdeck_core)
  add_test(NAME core COMMAND test_core ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  qt_add_executable(test_session tests/test_session.cpp src/session.hpp src/session.cpp)
  target_link_libraries(test_session PRIVATE flightdeck_core Qt6::Core Qt6::Gui Qt6::Qml Qt6::Test)
  if(FLIGHTDECK_ROS)
    target_link_libraries(test_session PRIVATE flightdeck_ros)
    target_compile_definitions(test_session PRIVATE FLIGHTDECK_ROS)
    add_test(NAME session COMMAND test_session $<TARGET_FILE:demo_publisher>)
  else()
    add_test(NAME session COMMAND test_session)
  endif()
  set_tests_properties(session PROPERTIES TIMEOUT 60)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME mcp COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mcp.py $<TARGET_FILE:flightdeck>)
  set_tests_properties(mcp PROPERTIES TIMEOUT 60)
  if(FLIGHTDECK_ROS)
    add_executable(test_ros tests/test_ros.cpp)
    target_link_libraries(test_ros flightdeck_ros)
    add_test(NAME ros COMMAND test_ros $<TARGET_FILE:demo_publisher>)
    set_tests_properties(ros PROPERTIES TIMEOUT 60 ENVIRONMENT "ROS_DOMAIN_ID=77")
  endif()
endif()

if(FLIGHTDECK_ROS)
  ament_package()
endif()
