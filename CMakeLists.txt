cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic -fvisibility=hidden)

SET(COMICZIP_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dmx_comic.c
        ${CMAKE_CURRENT_SOURCE_DIR}/cb_zip.c
        ${CMAKE_CURRENT_SOURCE_DIR}/comic_page.c
)

# zlib is the one of the solver: only its header is needed here
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/cb_zip.c PROPERTIES COMPILE_FLAGS "-sUSE_ZLIB=1")

SET(COMICZIP_INC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_filter(comiczip
        "${COMICZIP_SRC}"
        ""
        []
        ""
        "${COMICZIP_INC}"
        ""
        "1")
