set(QML
    main.qml
    format.js
    DaysPage.qml
    DayPage.qml
    LivePage.qml
    ChoicePage.qml
    ConfirmPage.qml
    Note.qml
    SettingItem.qml
    SettingsPage.qml
    TimePage.qml
)

if (STANDALONE)
    find_package(Qt6 REQUIRED COMPONENTS Qml Quick DBus)
    set(CMAKE_AUTOMOC ON)
    add_subdirectory(src)
    return()
endif()

find_package(ECM REQUIRED NO_MODULE)
find_package(AsteroidApp6 REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS DBus)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${ASTEROID_MODULE_PATH})
include(Asteroid6CMakeSettings)
include(Asteroid6Translations)

add_subdirectory(src)

configure_file(asteroid-heart.in ${CMAKE_CURRENT_BINARY_DIR}/asteroid-heart @ONLY)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/asteroid-heart DESTINATION ${CMAKE_INSTALL_BINDIR})

build_translations(i18n)
generate_desktop(${CMAKE_CURRENT_SOURCE_DIR} asteroid-heart)
