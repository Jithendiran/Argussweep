# For Qt programs: turns the D-Bus interfaces into plain Qt types. Nothing here blocks the window.
find_package(KF6Config REQUIRED)
add_library(argussweep_client STATIC types.cpp monitor_source.h dbus_source.cpp admin_access.cpp format.cpp unit_settings.cpp app_group.cpp)
target_link_libraries(argussweep_client PUBLIC argussweep_options Qt6::Core Qt6::DBus KF6::ConfigCore KF6::CoreAddons KF6::I18n KF6::Service)
target_compile_definitions(argussweep_client PUBLIC QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII QT_NO_KEYWORDS TRANSLATION_DOMAIN="argussweep")
