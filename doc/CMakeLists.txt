if (NOT WIN32)
    install(FILES enigma.6 DESTINATION ${CMAKE_INSTALL_MANDIR}/man6)
endif()

install(FILES
        index.html
        gpl.txt
        lgpl.txt
        DESTINATION ${CMAKE_INSTALL_DOCDIR})

install(DIRECTORY images
        DESTINATION ${CMAKE_INSTALL_DOCDIR}
        PATTERN "Makefile.am" EXCLUDE
        PATTERN ".gitignore" EXCLUDE)

install(DIRECTORY manual/images
        DESTINATION ${CMAKE_INSTALL_DOCDIR}/manual
        PATTERN "Makefile.am" EXCLUDE
        PATTERN ".gitignore" EXCLUDE)

install(FILES
        reference/ant_lua.txt
        reference/sounds.txt
        reference/soundset.lua
        reference/lua2xml
        reference/xml2lua
        reference/enigma-ref_ru.html
        DESTINATION ${CMAKE_INSTALL_DOCDIR}/reference)

install(DIRECTORY reference/images
        DESTINATION ${CMAKE_INSTALL_DOCDIR}/reference
        PATTERN "Makefile.am" EXCLUDE
        PATTERN ".gitignore" EXCLUDE)
