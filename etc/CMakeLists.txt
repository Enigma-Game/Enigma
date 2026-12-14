if (UNIX AND NOT APPLE)
    install(FILES enigma.png
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/48x48/apps)
    install(FILES enigma.png
            DESTINATION ${CMAKE_INSTALL_DATADIR}/pixmaps)
    install(FILES enigma.desktop
            DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES enigma.appdata.xml
            DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
endif()
