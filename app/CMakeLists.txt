find_package(KF6Config REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Network)
find_package(KF6IconThemes REQUIRED)
find_package(KF6Service REQUIRED)
find_package(KF6Notifications REQUIRED)

qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)
qt_add_library(argussweep_app STATIC)
set_source_files_properties(qml/Tones.qml qml/Hardware.qml qml/Sizes.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(argussweep_app
    URI io.github.jithendiran.Argussweep
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/io/github/jithendiran/Argussweep
    SOURCES
        session.cpp session.h offline.h settings.cpp settings.h formatter.h
        history.cpp history.h list_sync.h
        device_models.cpp device_models.h
        process_model.cpp process_model.h app_names.cpp app_names.h
        process_inspector.cpp process_inspector.h
        process_actions.cpp process_actions.h
        service_model.cpp service_model.h service_actions.cpp service_actions.h
        glyphs.cpp glyphs.h notifier.cpp notifier.h type_to_search.cpp type_to_search.h text_menu.cpp text_menu.h desktop_menu.cpp desktop_menu.h
    QML_FILES
        # The window and its pages
        qml/Main.qml qml/Sidebar.qml qml/OverviewPage.qml qml/DevicePage.qml qml/ProcessesPage.qml qml/ServicesPage.qml
        qml/ConnectedPage.qml qml/SettingsPage.qml
        # Popups
        qml/AppDialog.qml qml/AboutDialog.qml
        # What a page of the hardware is made of; Hardware.qml says which page has which of them
        qml/Hardware.qml qml/TilesBlock.qml qml/ChartsBlock.qml qml/CardsBlock.qml qml/ShareBlock.qml qml/DevicesBlock.qml
        qml/ProgramsBlock.qml qml/ThreadsBlock.qml qml/NoteBlock.qml qml/HealthBlock.qml qml/FansBlock.qml qml/UnlinkedBlock.qml
        # The details beside a page
        qml/InspectorFrame.qml qml/InspectorScroll.qml qml/ProcessPanel.qml qml/DevicePanel.qml qml/ServicePanel.qml qml/DrivePanel.qml
        # Shared parts
        qml/Page.qml qml/AccessBar.qml qml/StatusBanner.qml qml/Tabs.qml qml/CardTitle.qml qml/Fold.qml qml/Tile.qml qml/ChartCard.qml
        qml/ReadingsCard.qml qml/ReadingsFold.qml qml/MoreReadings.qml qml/ReadingRows.qml qml/ReadingRow.qml qml/ReadingValue.qml
        qml/DevicePicker.qml qml/Graph.qml qml/TopApps.qml qml/ProcessTable.qml qml/ProcessRow.qml qml/ProcessMenu.qml qml/TableTools.qml
        qml/LeftOut.qml qml/ColumnHeader.qml qml/PageSearch.qml qml/SettingsCard.qml qml/SettingRow.qml
        qml/Tones.qml qml/Sizes.qml qml/Panel.qml qml/PanelBackground.qml qml/TopicIcon.qml qml/AppIcon.qml qml/BigValue.qml
        qml/PlainLabel.qml qml/SmallLabel.qml qml/Meter.qml qml/Pill.qml qml/LockButton.qml qml/UnlockHelp.qml)
# The app's own sign, for the window when the icon theme does not have it.
foreach(size IN ITEMS 16 32 48 128)
    set(logo ${CMAKE_SOURCE_DIR}/data/icons/${size}x${size}/argussweep.png)
    set_source_files_properties(${logo} PROPERTIES QT_RESOURCE_ALIAS ${size}.png)
    list(APPEND LOGOS ${logo})
endforeach()
qt_add_resources(argussweep_app logo PREFIX "/io.github.jithendiran.Argussweep/logo" FILES ${LOGOS})
# The app's own line drawings, laid out like an icon theme: controls ask for them by name ("argussweep_lock") and the desktop
# gives them the colour of the text beside them.
file(GLOB GLYPHS CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} glyphs/*.svg)
foreach(glyph IN LISTS GLYPHS)
    get_filename_component(name ${glyph} NAME)
    set_source_files_properties(${glyph} PROPERTIES QT_RESOURCE_ALIAS "hicolor/scalable/actions/argussweep_${name}")
endforeach()
qt_add_resources(argussweep_app glyphs PREFIX "/io.github.jithendiran.Argussweep/icons" FILES ${GLYPHS})
target_include_directories(argussweep_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(argussweep_app PUBLIC argussweep_client KF6::I18nQml Qt6::Quick Qt6::QuickControls2 Qt6::Widgets Qt6::Network KF6::ConfigCore KF6::IconThemes KF6::Service KF6::Notifications)

qt_add_executable(argussweep main.cpp)
# Qt would look for plugins to link into the program and warn about each one; with shared libraries they are loaded later.
set_target_properties(argussweep PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
target_link_libraries(argussweep PRIVATE argussweep_app argussweep_appplugin)
install(TARGETS argussweep DESTINATION ${CMAKE_INSTALL_BINDIR})
