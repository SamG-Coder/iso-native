# These only know the public header.
add_executable(meadow meadow.c)
add_executable(explorer explorer.cpp world_file.hpp)
foreach(sample meadow explorer)
  target_link_libraries(${sample} PRIVATE iso)
  if(MSVC)
    target_compile_options(${sample} PRIVATE /utf-8)
  endif()
endforeach()
