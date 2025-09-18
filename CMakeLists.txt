cmake_minimum_required(VERSION 3.15)
project(3D_Scanner VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Set CMAKE_PREFIX_PATH to your Qt6 installation directory
list(APPEND CMAKE_PREFIX_PATH "/usr")

set(OpenCV_DIR "/usr/lib/aarch64-linux-gnu/cmake/opencv4")

# Find required packages
find_package(OpenCV REQUIRED)
find_package(Qt6 COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets REQUIRED)
#find_package(Qt5 COMPONENTS Core Gui Widgets REQUIRED)
find_package(Open3D REQUIRED)

# Add source files
set(SOURCES
    src/main.cpp
    src/mainwindow.cpp
    src/scanner.cpp
    src/open3dvisualizer.cpp
)

set(HEADERS
    include/mainwindow.h
    include/scanner.h
    include/open3dvisualizer.h
)

set(CMAKE_AUTOUIC_SEARCH_PATHS
    ${CMAKE_SOURCE_DIR}/ui)

# Create executable
add_executable(${PROJECT_NAME} ${SOURCES} ${HEADERS})

# Include directories
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    #${Qt6_INCLUDE_DIRS} 
)

# Link libraries
target_link_libraries(${PROJECT_NAME} PRIVATE
    ${OpenCV_LIBS}
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::OpenGL
    Qt6::OpenGLWidgets
    Open3D::Open3D
)

#target_link_libraries(${PROJECT_NAME} PRIVATE
#    ${OpenCV_LIBS}
#    Qt5::Core
#    Qt5::Gui
#    Qt5::Widgets
#    Qt5::OpenGL
#    Open3D::Open3D
#) 

# Add Qt6::OpenGL to the target_link_libraries of the 3D_Scanner_autogen target
#target_link_libraries(${PROJECT_NAME}_autogen PRIVATE Qt6::OpenGL) # Add this line