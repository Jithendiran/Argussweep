# Files that connect the programs to D-Bus, systemd, polkit and the app menu. Names come from cmake/Product.cmake.
set(LIBEXEC ${CMAKE_INSTALL_FULL_LIBEXECDIR})
function(argussweep_install template name destination)
    configure_file(${template} ${CMAKE_CURRENT_BINARY_DIR}/${name} @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${name} DESTINATION ${destination})
endfunction()

argussweep_install(monitor.service.in argussweepd.service lib/systemd/user)
argussweep_install(monitor.dbus.in ${PRODUCT_SERVICE_NAME}.service ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
argussweep_install(helper.service.in argussweep-helper.service lib/systemd/system)
argussweep_install(helper.dbus.in ${PRODUCT_HELPER_NAME}.service ${CMAKE_INSTALL_DATADIR}/dbus-1/system-services)
argussweep_install(helper.conf.in ${PRODUCT_HELPER_NAME}.conf ${CMAKE_INSTALL_DATADIR}/dbus-1/system.d)
argussweep_install(helper.policy.in ${PRODUCT_HELPER_NAME}.policy ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
argussweep_install(app.desktop.in ${PRODUCT_APP_ID}.desktop ${CMAKE_INSTALL_DATADIR}/applications)
# The app and its notification settings use the same name: argussweep.
# In a folder of its own, so that the tests can use this build folder like /usr/share.
configure_file(app.notifyrc.in ${CMAKE_CURRENT_BINARY_DIR}/knotifications6/argussweep.notifyrc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/knotifications6/argussweep.notifyrc DESTINATION ${CMAKE_INSTALL_DATADIR}/knotifications6)
# The app's icon, laid out like an icon theme: icons/<size>/argussweep.png
foreach(size 16 22 32 48 64 128 256 512)
    install(FILES icons/${size}x${size}/argussweep.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps)
endforeach()
