cmake_minimum_required(VERSION 3.14...3.22)

project(LiteKernelDocs)

# Prefer repo .venv when CMake was not given -DPython3_EXECUTABLE=... so `make
# all` / `cmake -S all` use the same interpreter as `make install-deps` / `make
# docs` (jinja2 from requirements.txt).
if(NOT Python3_EXECUTABLE)
  if(WIN32)
    set(_LITEKERNEL_REPO_VENV_PYTHON
        "${CMAKE_CURRENT_LIST_DIR}/../.venv/Scripts/python.exe")
  else()
    set(_LITEKERNEL_REPO_VENV_PYTHON "${CMAKE_CURRENT_LIST_DIR}/../.venv/bin/python")
  endif()
  if(EXISTS "${_LITEKERNEL_REPO_VENV_PYTHON}")
    set(Python3_EXECUTABLE
        "${_LITEKERNEL_REPO_VENV_PYTHON}"
        CACHE FILEPATH "Python for documentation (repo .venv)")
  endif()
endif()

# Use one Python for m.css (doxygen.py): same interpreter that should have
# jinja2/Pygments from `pip install -r requirements.txt`.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
  COMMAND "${Python3_EXECUTABLE}" -c "import jinja2"
  RESULT_VARIABLE _LITEKERNEL_JINJA_IMPORT
  ERROR_QUIET OUTPUT_QUIET)
if(NOT _LITEKERNEL_JINJA_IMPORT EQUAL 0)
  message(
    FATAL_ERROR
      "Python module 'jinja2' not found for:\n  ${Python3_EXECUTABLE}\n"
      "From the repo root, create the venv and install docs deps (recommended):\n"
      "  make install-deps\n"
      "Or install into this interpreter:\n"
      "  ${Python3_EXECUTABLE} -m pip install -r \"${CMAKE_CURRENT_LIST_DIR}/../requirements.txt\""
  )
endif()

# ---- Dependencies ----

include(../cmake/CPM.cmake)

cpmaddpackage("gh:mosra/m.css#a0d292ec311b97fefd21e93cdefb60f88d19ede6")
cpmaddpackage(NAME LiteKernel SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/..)

# ---- Doxygen variables ----

# set Doxyfile variables
set(DOXYGEN_PROJECT_NAME LiteKernel)
set(DOXYGEN_PROJECT_VERSION ${LiteKernel_VERSION})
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
