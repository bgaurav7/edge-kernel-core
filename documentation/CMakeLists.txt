cmake_minimum_required(VERSION 3.14...3.22)

project(CortexKernelDocs)

# Use one Python for m.css (doxygen.py): same interpreter that should have jinja2/Pygments from `pip install -r requirements.txt`.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
  COMMAND "${Python3_EXECUTABLE}" -c "import jinja2"
  RESULT_VARIABLE _CK_JINJA_IMPORT
  ERROR_QUIET
  OUTPUT_QUIET
)
if(NOT _CK_JINJA_IMPORT EQUAL 0)
  message(
    FATAL_ERROR
      "Python module 'jinja2' not found for:\n  ${Python3_EXECUTABLE}\n"
      "Install docs dependencies with the same interpreter, e.g.:\n"
      "  ${Python3_EXECUTABLE} -m pip install -r \"${CMAKE_CURRENT_LIST_DIR}/../requirements.txt\""
  )
endif()

# ---- Dependencies ----

include(../cmake/CPM.cmake)

cpmaddpackage("gh:mosra/m.css#a0d292ec311b97fefd21e93cdefb60f88d19ede6")
cpmaddpackage(NAME CortexKernel SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/..)

# ---- Doxygen variables ----

# set Doxyfile variables
set(DOXYGEN_PROJECT_NAME CortexKernel)
set(DOXYGEN_PROJECT_VERSION ${CortexKernel_VERSION})
set(DOXYGEN_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(DOXYGEN_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/doxygen")

configure_file(${CMAKE_CURRENT_LIST_DIR}/Doxyfile
               ${CMAKE_CURRENT_BINARY_DIR}/Doxyfile)

configure_file(${CMAKE_CURRENT_LIST_DIR}/conf.py
               ${CMAKE_CURRENT_BINARY_DIR}/conf.py)

add_custom_target(
  GenerateDocs
  ${CMAKE_COMMAND} -E make_directory "${DOXYGEN_OUTPUT_DIRECTORY}"
  COMMAND "${Python3_EXECUTABLE}" "${m.css_SOURCE_DIR}/documentation/doxygen.py"
          "${CMAKE_CURRENT_BINARY_DIR}/conf.py"
  COMMAND echo "Docs written to: ${DOXYGEN_OUTPUT_DIRECTORY}"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
