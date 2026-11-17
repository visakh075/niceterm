# ==============================================================================
# QtAppInstall.cmake - Standardized Cross-Platform Install Rules
# Part of qt-buildkit
# ==============================================================================

include_guard(GLOBAL)
if(POLICY CMP0177)
    cmake_policy(SET CMP0177 NEW)
endif()
include(GNUInstallDirs)

# Function: qtapp_install_targets
# Installs runtime binaries into appropriate target directory
function(qtapp_install_targets)
    if(WIN32)
        set(_BINDIR ".")
    else()
        set(_BINDIR "${CMAKE_INSTALL_BINDIR}")
    endif()
    install(TARGETS ${ARGN}
        RUNTIME DESTINATION "${_BINDIR}"
        BUNDLE DESTINATION "."
    )
endfunction()

# Function: qtapp_install_directory
# Installs an asset/resource directory into appropriate destination
function(qtapp_install_directory DIR_PATH)
    cmake_parse_arguments(ARG "" "DESTINATION" "" ${ARGN})
    if(NOT ARG_DESTINATION)
        if(WIN32)
            set(ARG_DESTINATION ".")
        else()
            set(ARG_DESTINATION "${CMAKE_INSTALL_DATADIR}/${QTAPP_ID}")
        endif()
    endif()
    install(DIRECTORY "${DIR_PATH}" DESTINATION "${ARG_DESTINATION}")
endfunction()

# Function: qtapp_install_linux_metadata
# Installs desktop launcher and hicolor icons on Linux
function(qtapp_install_linux_metadata)
    if(NOT WIN32)
        cmake_parse_arguments(ARG "" "DESKTOP_FILE;ICONS_DIR" "" ${ARGN})
        
        # If no desktop file provided, generate one from template
        if(NOT ARG_DESKTOP_FILE)
            set(ARG_DESKTOP_FILE "${CMAKE_CURRENT_BINARY_DIR}/generated/${QTAPP_ID}.desktop")
            set(QTAPP_MAIN_EXE "${QTAPP_ID}")
            configure_file(
                "${QT_BUILDKIT_DIR}/templates/app.desktop.in"
                "${ARG_DESKTOP_FILE}"
                @ONLY
            )
        endif()

        # Install desktop file if given or generated
        if(ARG_DESKTOP_FILE AND EXISTS "${ARG_DESKTOP_FILE}")
            install(FILES "${ARG_DESKTOP_FILE}" DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
        endif()

        # Install standard icons if found
        if(ARG_ICONS_DIR AND IS_DIRECTORY "${ARG_ICONS_DIR}")
            # Check SVG icon
            set(_SVG_ICON "${ARG_ICONS_DIR}/${QTAPP_ID}.svg")
            if(EXISTS "${_SVG_ICON}")
                install(FILES "${_SVG_ICON}" DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
            endif()

            # Check PNG resolutions
            foreach(_SIZE 16 32 48 64 128 256 512)
                set(_PNG_ICON "${ARG_ICONS_DIR}/${QTAPP_ID}-${_SIZE}.png")
                if(NOT EXISTS "${_PNG_ICON}" AND _SIZE EQUAL 512)
                    set(_PNG_ICON "${ARG_ICONS_DIR}/${QTAPP_ID}.png")
                endif()
                if(EXISTS "${_PNG_ICON}")
                    install(FILES "${_PNG_ICON}" DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${_SIZE}x${_SIZE}/apps" RENAME "${QTAPP_ID}.png")
                endif()
            endforeach()
        endif()
    endif()
endfunction()
