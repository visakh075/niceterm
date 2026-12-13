# ==============================================================================
# QtAppDefaults.cmake - Standardized Qt 6 Application Configuration
# Part of qt-buildkit
# ==============================================================================

include_guard(GLOBAL)

# Standardize CMake Policies if available
if(POLICY CMP0177)
    cmake_policy(SET CMP0177 NEW)
endif()

# Determine buildkit root directory
get_filename_component(QT_BUILDKIT_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

# Macro: qtapp_init
# Reads qtapp.json from current source dir, defines project variables, standardizes flags
macro(qtapp_init)
    set(QTAPP_JSON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/qtapp.json")
    if(EXISTS "${QTAPP_JSON_FILE}")
        file(READ "${QTAPP_JSON_FILE}" _QTAPP_JSON_RAW)
        
        # Read Identity
        string(JSON QTAPP_NAME GET "${_QTAPP_JSON_RAW}" "name")
        string(JSON QTAPP_ID GET "${_QTAPP_JSON_RAW}" "id")
        string(JSON QTAPP_VERSION GET "${_QTAPP_JSON_RAW}" "version")
        
        # Optional fields with defaults
        string(JSON _QTAPP_HAS_PUB ERROR_VARIABLE _ERR_PUB GET "${_QTAPP_JSON_RAW}" "publisher")
        if(NOT _ERR_PUB)
            set(QTAPP_PUBLISHER "${_QTAPP_HAS_PUB}")
        else()
            set(QTAPP_PUBLISHER "${QTAPP_NAME} Project")
        endif()

        string(JSON _QTAPP_HAS_DESC ERROR_VARIABLE _ERR_DESC GET "${_QTAPP_JSON_RAW}" "description")
        if(NOT _ERR_DESC)
            set(QTAPP_DESCRIPTION "${_QTAPP_HAS_DESC}")
        else()
            set(QTAPP_DESCRIPTION "${QTAPP_NAME} Application")
        endif()

        string(JSON _QTAPP_HAS_STD ERROR_VARIABLE _ERR_STD GET "${_QTAPP_JSON_RAW}" "cxx_standard")
        if(NOT _ERR_STD)
            set(QTAPP_CXX_STANDARD "${_QTAPP_HAS_STD}")
        else()
            set(QTAPP_CXX_STANDARD 17)
        endif()

        # Parse Qt Components list
        string(JSON _QTAPP_COMPONENTS_COUNT ERROR_VARIABLE _ERR_CC GET "${_QTAPP_JSON_RAW}" "qt_components")
        if(NOT _ERR_CC)
            string(JSON _LEN LENGTH "${_QTAPP_JSON_RAW}" "qt_components")
            set(QTAPP_QT_COMPONENTS "")
            math(EXPR _LEN_MINUS_1 "${_LEN} - 1")
            foreach(_IDX RANGE 0 ${_LEN_MINUS_1})
                string(JSON _COMP GET "${_QTAPP_JSON_RAW}" "qt_components" ${_IDX})
                list(APPEND QTAPP_QT_COMPONENTS "${_COMP}")
            endforeach()
        else()
            set(QTAPP_QT_COMPONENTS Core Gui Widgets Network Svg SerialPort Test)
        endif()
    else()
        if(NOT QTAPP_NAME)
            set(QTAPP_NAME "${PROJECT_NAME}")
        endif()
        if(NOT QTAPP_ID)
            string(TOLOWER "${QTAPP_NAME}" QTAPP_ID)
        endif()
        if(NOT QTAPP_VERSION)
            set(QTAPP_VERSION "${PROJECT_VERSION}")
        endif()
        if(NOT QTAPP_CXX_STANDARD)
            set(QTAPP_CXX_STANDARD 17)
        endif()
        if(NOT QTAPP_QT_COMPONENTS)
            set(QTAPP_QT_COMPONENTS Core Gui Widgets Network Svg SerialPort Test)
        endif()
    endif()

    string(TOUPPER "${QTAPP_ID}" QTAPP_ID_UPPER)

    # Prefer exact Git / Drone tag version, falling back to latest reachable tag (e.g. v1.2.3 -> 1.2.3)
    set(_QTAPP_TAG_VERSION "")
    if(DEFINED ENV{DRONE_TAG} AND NOT "$ENV{DRONE_TAG}" STREQUAL "")
        set(_QTAPP_TAG_VERSION "$ENV{DRONE_TAG}")
    else()
        execute_process(
            COMMAND git describe --tags --exact-match HEAD
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            OUTPUT_VARIABLE _QTAPP_TAG_VERSION
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        if(NOT _QTAPP_TAG_VERSION)
            execute_process(
                COMMAND git describe --tags --abbrev=0
                WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
                OUTPUT_VARIABLE _QTAPP_TAG_VERSION
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET
            )
        endif()
    endif()
    if(_QTAPP_TAG_VERSION MATCHES "^v?([0-9]+\\.[0-9]+\\.[0-9]+)$")
        set(QTAPP_VERSION "${CMAKE_MATCH_1}")
    endif()

    # Version breakdown
    if(QTAPP_VERSION MATCHES "([0-9]+)\\.([0-9]+)\\.([0-9]+)")
        set(QTAPP_VERSION_MAJOR "${CMAKE_MATCH_1}")
        set(QTAPP_VERSION_MINOR "${CMAKE_MATCH_2}")
        set(QTAPP_VERSION_PATCH "${CMAKE_MATCH_3}")
    else()
        set(QTAPP_VERSION_MAJOR 1)
        set(QTAPP_VERSION_MINOR 0)
        set(QTAPP_VERSION_PATCH 0)
    endif()

    # Git metadata
    execute_process(
        COMMAND git rev-parse --short HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE QTAPP_GIT_HASH
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(NOT QTAPP_GIT_HASH)
        set(QTAPP_GIT_HASH "release")
    endif()

    # Standard C++ rules
    set(CMAKE_CXX_STANDARD ${QTAPP_CXX_STANDARD})
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)

    # Standard Qt build automations
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTORCC ON)
    set(CMAKE_AUTOUIC ON)

    # Find Qt (Qt 6 primary, Qt 5 fallback with Qt6::* imported target aliases)
    find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS ${QTAPP_QT_COMPONENTS})
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS ${QTAPP_QT_COMPONENTS})

    # If building against Qt 5 on legacy host, provide Qt6::* compatibility aliases
    if(NOT TARGET Qt6::Core AND TARGET Qt5::Core)
        foreach(_COMP ${QTAPP_QT_COMPONENTS})
            if(TARGET Qt5::${_COMP} AND NOT TARGET Qt6::${_COMP})
                add_library(Qt6::${_COMP} INTERFACE IMPORTED)
                target_link_libraries(Qt6::${_COMP} INTERFACE Qt5::${_COMP})
            endif()
        endforeach()
        message(STATUS "[qt-buildkit] Provided Qt6::* compatibility aliases for Qt 5.x (${Qt5_VERSION})")
    endif()

    # Optional Qt standard project setup (Qt 6.3+)
    if(COMMAND qt_standard_project_setup)
        qt_standard_project_setup()
    endif()

    # Version header generation
    set(QTAPP_VERSION_H_IN "${QT_BUILDKIT_DIR}/templates/Version.h.in")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/core/Version.h.in")
        set(QTAPP_VERSION_H_IN "${CMAKE_CURRENT_SOURCE_DIR}/src/core/Version.h.in")
    endif()

    # Expose uppercase and lower variables for backward compatibility
    set(${QTAPP_ID_UPPER}_VERSION_MAJOR "${QTAPP_VERSION_MAJOR}")
    set(${QTAPP_ID_UPPER}_VERSION_MINOR "${QTAPP_VERSION_MINOR}")
    set(${QTAPP_ID_UPPER}_VERSION_PATCH "${QTAPP_VERSION_PATCH}")
    set(${QTAPP_ID_UPPER}_VERSION_STRING "${QTAPP_VERSION}")
    set(${QTAPP_ID_UPPER}_GIT_HASH "${QTAPP_GIT_HASH}")

    configure_file(
        "${QTAPP_VERSION_H_IN}"
        "${CMAKE_CURRENT_BINARY_DIR}/generated/Version.h"
        @ONLY
    )

    # Windows Resource generation (.rc)
    if(WIN32)
        set(QTAPP_RC_IN "${QT_BUILDKIT_DIR}/templates/app.rc.in")
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/${QTAPP_ID}.rc.in")
            set(QTAPP_RC_IN "${CMAKE_CURRENT_SOURCE_DIR}/resources/${QTAPP_ID}.rc.in")
        endif()
        
        set(QTAPP_ICO_PATH "${CMAKE_CURRENT_SOURCE_DIR}/resources/${QTAPP_ID}.ico")
        configure_file(
            "${QTAPP_RC_IN}"
            "${CMAKE_CURRENT_BINARY_DIR}/generated/${QTAPP_ID}.rc"
            @ONLY
        )
        set(QTAPP_WIN32_RESOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/${QTAPP_ID}.rc")
    else()
        set(QTAPP_WIN32_RESOURCE "")
    endif()

    message(STATUS "[qt-buildkit] Initialized ${QTAPP_NAME} v${QTAPP_VERSION} (${QTAPP_GIT_HASH}) - Qt ${Qt6_VERSION}")
endmacro()

# Function: qtapp_add_gui_executable
# Creates a GUI executable that hides the console on Windows and embeds the icon/.rc
function(qtapp_add_gui_executable TARGET_NAME)
    cmake_parse_arguments(ARG "" "" "SOURCES;LINKS;INCLUDES" ${ARGN})
    
    if(WIN32)
        add_executable(${TARGET_NAME} WIN32 ${ARG_SOURCES} ${QTAPP_WIN32_RESOURCE})
    else()
        add_executable(${TARGET_NAME} ${ARG_SOURCES})
    endif()

    if(ARG_INCLUDES)
        target_include_directories(${TARGET_NAME} PRIVATE ${ARG_INCLUDES})
    endif()
    target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

    if(ARG_LINKS)
        target_link_libraries(${TARGET_NAME} PRIVATE ${ARG_LINKS})
    endif()
endfunction()

# Function: qtapp_add_console_executable
# Creates a console executable (keeps console open on Windows)
function(qtapp_add_console_executable TARGET_NAME)
    cmake_parse_arguments(ARG "" "" "SOURCES;LINKS;INCLUDES" ${ARGN})
    
    add_executable(${TARGET_NAME} ${ARG_SOURCES})

    if(ARG_INCLUDES)
        target_include_directories(${TARGET_NAME} PRIVATE ${ARG_INCLUDES})
    endif()
    target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

    if(ARG_LINKS)
        target_link_libraries(${TARGET_NAME} PRIVATE ${ARG_LINKS})
    endif()
endfunction()
