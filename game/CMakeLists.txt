# The game. It uses the library through its public header only.
file(GLOB GAME_LAND CONFIGURE_DEPENDS land/*.cpp land/*.hpp)
add_library(land STATIC ${GAME_LAND})
target_include_directories(land PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(land PUBLIC iso_options)
