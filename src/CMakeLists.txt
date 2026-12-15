add_library(qpassd1680 SHARED
    Plugin/Plugin.cpp
    Platform/Integration.cpp
    Platform/RefreshPolicy.cpp
    Platform/Screen.cpp
    Platform/Window.cpp
    Platform/Cursor.cpp
    Platform/FramePresenter.cpp
    Platform/BackingStore.cpp
    Input/MouseDevice.cpp
    Input/KeyboardDevice.cpp
    Config/Config.cpp
)

target_include_directories(qpassd1680 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/Platform
    ${CMAKE_CURRENT_SOURCE_DIR}/Input
    ${CMAKE_CURRENT_SOURCE_DIR}/Config
)

target_link_libraries(qpassd1680 PRIVATE Qt6::Gui Qt6::GuiPrivate ssd1680)

if(QT6_INSTALL_PLUGINS)
    install(TARGETS qpassd1680 DESTINATION ${QT6_INSTALL_PLUGINS}/platforms)
    install(FILES ${CMAKE_SOURCE_DIR}/config/qpa_ssd1680.json
            DESTINATION ${CMAKE_INSTALL_DATADIR}/qpa_ssd1680)
endif()
