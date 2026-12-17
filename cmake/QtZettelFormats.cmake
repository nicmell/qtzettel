# qtzettel_add_format(<name> [REQUIRED] [SOURCES <file>...] [LIBRARIES <library>...]
#     [QML_URI <uri> [QML_FILES <file>...] [ICONS <phosphor icon>...]]) makes the static library
# qtzettel_<name> of a format, which links qtzettel_core publicly and <library> privately, and has
# its folder as a public include folder. With QML_URI, the library is the QML module <uri>, with its
# plugin qtzettel_<name>plugin, and links qtzettel_base publicly. Its QML files find each icon as
# "icons/<icon>.svg". The option QTZETTEL_FORMAT_<NAME> leaves the format out, unless it is
# REQUIRED. At the end of the configure, a format that reaches another format or the shell stops the
# configure, and so does a core that reaches md4c or a format.
function(qtzettel_add_format name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "REQUIRED" "QML_URI"
        "SOURCES;LIBRARIES;QML_FILES;ICONS")
    if(NOT arg_REQUIRED)
        string(TOUPPER "QTZETTEL_FORMAT_${name}" option_name)
        option(${option_name} "Build the format ${name}" ON)
        if(NOT ${option_name})
            return()
        endif()
    endif()
    set(target qtzettel_${name})
    add_library(${target} STATIC ${arg_SOURCES})
    target_include_directories(${target} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(${target} PUBLIC qtzettel_core PRIVATE ${arg_LIBRARIES})
    if(arg_QML_URI)
        set(icons)
        if(arg_ICONS)
            qtuilib_phosphor_icons(icons ${arg_ICONS})
            set(license ${PROJECT_SOURCE_DIR}/external/qtuilib/node_modules/@phosphor-icons/core/LICENSE)
            set_source_files_properties(${license} PROPERTIES QT_RESOURCE_ALIAS icons/LICENSE)
            list(APPEND icons ${license})
        endif()
        qt_add_qml_module(${target}
            URI ${arg_QML_URI}
            QML_FILES ${arg_QML_FILES}
            RESOURCES ${icons}
            DEPENDENCIES QtZettel.Base
        )
        target_link_libraries(${target} PUBLIC qtzettel_base)
        if(QTZETTEL_LINT)
            add_test(NAME qmllint:${name} COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}
                --target ${target}_qmllint)
        endif()
    endif()
    qtzettel_checks(${target})
    set_property(GLOBAL APPEND PROPERTY QTZETTEL_FORMATS ${target})
    get_property(deferred GLOBAL PROPERTY QTZETTEL_FORMAT_LINKS_DEFERRED)
    if(NOT deferred)
        set_property(GLOBAL PROPERTY QTZETTEL_FORMAT_LINKS_DEFERRED TRUE)
        cmake_language(DEFER DIRECTORY ${CMAKE_SOURCE_DIR}
            CALL _qtzettel_check_format_links)
    endif()
endfunction()

# The targets that <target> links directly, with no generator expression but $<LINK_ONLY:>.
function(_qtzettel_linked_targets target output)
    get_target_property(links ${target} LINK_LIBRARIES)
    get_target_property(interface_links ${target} INTERFACE_LINK_LIBRARIES)
    set(targets)
    foreach(link IN LISTS links interface_links)
        if(link MATCHES "^\\$<LINK_ONLY:([^>]+)>$")
            set(link ${CMAKE_MATCH_1})
        endif()
        if(NOT TARGET "${link}")
            continue()
        endif()
        get_target_property(aliased ${link} ALIASED_TARGET)
        if(aliased)
            set(link ${aliased})
        endif()
        get_target_property(imported ${link} IMPORTED)
        if(NOT imported)
            list(APPEND targets ${link})
        endif()
    endforeach()
    set(${output} ${targets} PARENT_SCOPE)
endfunction()

# The first target of <forbidden> that <target> reaches through its links, or an empty string.
function(_qtzettel_first_reached target forbidden output)
    _qtzettel_linked_targets(${target} pending)
    set(seen ${target})
    while(pending)
        list(POP_FRONT pending next)
        if(next IN_LIST seen)
            continue()
        endif()
        list(APPEND seen ${next})
        if(next IN_LIST forbidden)
            set(${output} ${next} PARENT_SCOPE)
            return()
        endif()
        _qtzettel_linked_targets(${next} links)
        list(APPEND pending ${links})
    endwhile()
    set(${output} "" PARENT_SCOPE)
endfunction()

function(_qtzettel_check_format_links)
    get_property(formats GLOBAL PROPERTY QTZETTEL_FORMATS)
    foreach(format IN LISTS formats)
        _qtzettel_first_reached(${format} "${formats};qtzettel_ui" reached)
        if(reached)
            message(FATAL_ERROR "The format ${format} links ${reached}. A format links neither "
                "another format nor the shell.")
        endif()
    endforeach()
    _qtzettel_first_reached(qtzettel_core "${formats};md4c" reached)
    if(reached)
        message(FATAL_ERROR "qtzettel_core links ${reached}. The core links neither md4c nor a "
            "format.")
    endif()
endfunction()
