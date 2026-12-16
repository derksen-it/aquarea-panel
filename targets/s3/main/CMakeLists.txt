include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/register_app.cmake")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/Kconfig.projbuild")
