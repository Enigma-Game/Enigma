add_library(enigma-core
    ecl_alist.hh
    ecl_argp.cc
    ecl_argp.hh
    ecl_array2.hh
    ecl_buffer.cc
    ecl_buffer.hh
    ecl_cache.hh
    ecl_dict.cc
    ecl_dict.hh
    ecl_error.hh
    ecl_font.cc
    ecl_font.hh
    ecl_geom.cc
    ecl_geom.hh
    ecl_math.cc
    ecl_math.hh
    ecl_sdl.cc
    ecl_sdl.hh
    ecl_sys_localename.cc
    ecl_system.hh
    ecl_system.cc
    ecl_utf.cc
    ecl_utf.hh
    ecl_util.cc
    ecl_util.hh
    ecl_video.cc
    ecl_video.hh
)
target_compile_definitions(enigma-core PRIVATE HAVE_CONFIG_H=1)
target_include_directories(enigma-core
    PUBLIC .
    PRIVATE ${CMAKE_BINARY_DIR})
target_link_libraries(enigma-core
    SDL3::SDL3
    SDL3_image::SDL3_image
    SDL3_ttf::SDL3_ttf)
