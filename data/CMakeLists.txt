install(FILES
        api1init.lua
        api2init.lua
        enigma_conf.lua
        models.lua
        models-2d.lua
        models-16.lua
        models-32.lua
        models-40.lua
        models-48.lua
        models-64.lua
        startup.lua
        sound-defaults.lua
        compat.lua
        security.lua
        ratings.xml
        DESTINATION ${ENIGMA_INSTALL_DATADIR})

install(DIRECTORY
        fonts
        gfx
        gfx16
        gfx32
        gfx32-050
        gfx32-retro
        gfx32-retro2
        gfx40
        gfx48
        gfx64
        levels
        music
        schemas
        soundsets
        DESTINATION ${ENIGMA_INSTALL_DATADIR}
        PATTERN "Makefile.am" EXCLUDE
        PATTERN "CMakeLists.txt" EXCLUDE
        PATTERN ".gitignore" EXCLUDE
        PATTERN "mkfonts.sh" EXCLUDE)

install(DIRECTORY locale
        DESTINATION ${ENIGMA_INSTALL_DATADIR}
        FILES_MATCHING PATTERN "*.po")

