add_executable(tolua tolua.c toluabind.c toluabind.h)
target_link_libraries(tolua lua)
if (UNIX AND NOT APPLE)
    target_link_libraries(tolua m)
endif()

if (ENIGMA_BUILD_TOOLS)
    add_executable(ttf2bmf ttf2bmf.cc getopt.c getopt1.c getopt.h)
    target_compile_definitions(ttf2bmf PRIVATE HAVE_CONFIG_H=1)
    target_include_directories(ttf2bmf PRIVATE ${CMAKE_BINARY_DIR})
    target_link_libraries(ttf2bmf PRIVATE SDL3::SDL3 SDL3_ttf::SDL3_ttf)
endif()

