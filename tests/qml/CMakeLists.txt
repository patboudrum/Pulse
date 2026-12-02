# QML interaction tests (qmltestrunner ships with qt6-qtdeclarative-devel). Skipped, with a notice, when the
# runner is not installed.
find_program(PULSE_QMLTESTRUNNER NAMES qmltestrunner-qt6 qmltestrunner
    HINTS "${Qt6_DIR}/../../../bin" "$ENV{QTDIR}/bin" "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}")
if(NOT PULSE_QMLTESTRUNNER)
    message(STATUS "qmltestrunner not found: the QML tests are skipped")
    return()
endif()

# The component under test is copied next to the test (QML finds siblings by directory, as in the app).
configure_file("${PROJECT_SOURCE_DIR}/qml/PulseSlider.qml" "${CMAKE_CURRENT_BINARY_DIR}/PulseSlider.qml" COPYONLY)
foreach(qml_file PlayerActions PlayerMenuBar PulseAction PulseMenu PulseMenuBarItem PulseMenuItem PulseMenuSeparator
        EqualizerModule PlaylistModule LibraryModule LibraryPane AlbumArtModule LyricsModule BigClockModule WaveformModule MarqueeText TrayIcon OnlineConsentDialog CoverImage ModuleHeader ModuleDock DetachedWindow GlassPanel ResizeHandles PulseTextButton PulseToolTip PulseDialog SkinsDialog IconButton Icon)
    configure_file("${PROJECT_SOURCE_DIR}/qml/${qml_file}.qml" "${CMAKE_CURRENT_BINARY_DIR}/${qml_file}.qml" COPYONLY)
endforeach()
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_pulseslider.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_pulseslider.qml" COPYONLY)
add_test(NAME test_qml_pulseslider
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_pulseslider.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_pulseslider PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_playeractions.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_playeractions.qml" COPYONLY)
add_test(NAME test_qml_playeractions
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_playeractions.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_playeractions PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_equalizermodule.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_equalizermodule.qml" COPYONLY)
add_test(NAME test_qml_equalizermodule
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_equalizermodule.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_equalizermodule PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_playlistmodule.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_playlistmodule.qml" COPYONLY)
add_test(NAME test_qml_playlistmodule
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_playlistmodule.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_playlistmodule PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_librarymodule.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_librarymodule.qml" COPYONLY)
add_test(NAME test_qml_librarymodule
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_librarymodule.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_librarymodule PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_moduleheader.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_moduleheader.qml" COPYONLY)
add_test(NAME test_qml_moduleheader
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_moduleheader.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_moduleheader PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_moduledock.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_moduledock.qml" COPYONLY)
add_test(NAME test_qml_moduledock
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_moduledock.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_moduledock PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_detachedwindow.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_detachedwindow.qml" COPYONLY)
add_test(NAME test_qml_detachedwindow
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_detachedwindow.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_detachedwindow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_skinsdialog.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_skinsdialog.qml" COPYONLY)
add_test(NAME test_qml_skinsdialog
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_skinsdialog.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_skinsdialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cover-red.png" "${CMAKE_CURRENT_BINARY_DIR}/cover-red.png" COPYONLY)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_albumartmodule.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_albumartmodule.qml" COPYONLY)
add_test(NAME test_qml_albumartmodule
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_albumartmodule.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_albumartmodule PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_lyricsmodule.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_lyricsmodule.qml" COPYONLY)
add_test(NAME test_qml_lyricsmodule
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_lyricsmodule.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_lyricsmodule PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_trayicon.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_trayicon.qml" COPYONLY)
add_test(NAME test_qml_trayicon
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_trayicon.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_trayicon PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The Windows tray backend uses Qt Labs Platform: tested wherever that exists.
find_package(Qt6 6.8 QUIET COMPONENTS LabsPlatform)
if(Qt6LabsPlatform_FOUND)
    configure_file("${PROJECT_SOURCE_DIR}/qml/TrayBackendWindows.qml" "${CMAKE_CURRENT_BINARY_DIR}/TrayBackendWindows.qml" COPYONLY)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_traybackendwindows.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_traybackendwindows.qml" COPYONLY)
    add_test(NAME test_qml_traybackendwindows
        COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
                -input "${CMAKE_CURRENT_BINARY_DIR}/tst_traybackendwindows.qml"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(test_qml_traybackendwindows PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
else()
    message(STATUS "Qt Labs Platform not found: the Windows tray backend test is skipped")
endif()

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_onlineconsentdialog.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_onlineconsentdialog.qml" COPYONLY)
add_test(NAME test_qml_onlineconsentdialog
    COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
            -input "${CMAKE_CURRENT_BINARY_DIR}/tst_onlineconsentdialog.qml"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(test_qml_onlineconsentdialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

foreach(name bigclockmodule waveformmodule marqueetext)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tst_${name}.qml" "${CMAKE_CURRENT_BINARY_DIR}/tst_${name}.qml" COPYONLY)
    add_test(NAME test_qml_${name}
        COMMAND "${PULSE_QMLTESTRUNNER}" -import "${CMAKE_CURRENT_SOURCE_DIR}/imports"
                -input "${CMAKE_CURRENT_BINARY_DIR}/tst_${name}.qml"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(test_qml_${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()
