add_executable(ssd1680-example main.cpp)
target_link_libraries(ssd1680-example PRIVATE ssd1680)
set_target_properties(ssd1680-example PROPERTIES AUTOMOC OFF)
