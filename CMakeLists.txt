cmake_minimum_required(VERSION 3.10)
project(gcode CXX)

option(AVEC_VUE "Compiler l'action view (demande Irrlicht)" ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Eigen3 REQUIRED NO_MODULE)

add_executable(gcode src/main.cc src/mcode.cxx src/filereader.cxx src/header.cxx src/gcodeobjet.cc src/analyse.cxx)
target_compile_options(gcode PRIVATE -Wall)
target_link_libraries(gcode PRIVATE Eigen3::Eigen)
# le code inclut <eigen3/Eigen/Dense>
get_target_property(EIGEN_DIR Eigen3::Eigen INTERFACE_INCLUDE_DIRECTORIES)
target_include_directories(gcode SYSTEM PRIVATE ${EIGEN_DIR}/..)

if(AVEC_VUE)
  find_library(IRRLICHT Irrlicht)
  if(NOT IRRLICHT)
    message(FATAL_ERROR "Irrlicht introuvable: installez libirrlicht-dev ou utilisez -DAVEC_VUE=OFF")
  endif()
  target_sources(gcode PRIVATE src/irrlicht_function.cxx src/trackball.cc src/CSceneGcodeNode.cc)
  target_link_libraries(gcode PRIVATE ${IRRLICHT})
else()
  target_compile_definitions(gcode PRIVATE SANS_VUE)
endif()

install(TARGETS gcode DESTINATION bin)

enable_testing()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME gcode COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_gcode.py $<TARGET_FILE:gcode>)
endif()
