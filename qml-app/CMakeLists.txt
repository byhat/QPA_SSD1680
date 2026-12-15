find_package(Qt6 6.4 REQUIRED COMPONENTS Quick)

add_executable(qml-ssd1680 main.cpp)
target_link_libraries(qml-ssd1680 PRIVATE Qt6::Quick)

# при запуске из каталога сборки Main.qml берётся прямо из исходников:
# загрузчик ищет его по пути, зашитому на этапе сборки, и не может
# подхватить устаревшую копию
target_compile_definitions(qml-ssd1680 PRIVATE
    QPA_SSD1680_QML_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

# демо ставится вместе с плагином
if(QT6_INSTALL_PLUGINS)
    install(TARGETS qml-ssd1680 DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES Main.qml DESTINATION ${CMAKE_INSTALL_DATADIR}/qpa_ssd1680)
endif()
