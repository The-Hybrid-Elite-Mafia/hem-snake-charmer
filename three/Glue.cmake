# HEM Snake Charmer 3D shares the original's plugin and standalone code, so the two behave the same.
# This makes a copy in the build folder with the 3D version's own names, ids and settings folder,
# and stops the build if anything to be changed is not found.
set(HSC3_GLUE "${CMAKE_CURRENT_BINARY_DIR}/three")
function(hsc3_copy from)   # then pairs: old text, new text
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/${from}")
    file(READ "${PROJECT_SOURCE_DIR}/${from}" text)
    set(pairs ${ARGN})
    while(pairs)
        list(POP_FRONT pairs old new)
        string(FIND "${text}" "${old}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "3D copy of ${from}: \"${old}\" is not there")
        endif()
        string(REPLACE "${old}" "${new}" text "${text}")
    endwhile()
    get_filename_component(name "${from}" NAME)
    file(WRITE "${HSC3_GLUE}/${name}" "${text}")
endfunction()
