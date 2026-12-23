# Install rules for both executables and the desktop files:
#   cmake --install build/linux-release --prefix ~/.local
include(GNUInstallDirs)
foreach(program pizza2-native pizza2-launcher)
    if(TARGET ${program})
        install(TARGETS ${program} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    endif()
endforeach()
set(app_id io.github.sergen213.Pizza2Native)
install(FILES ${app_id}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${app_id}.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES icon/pizza2-native.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES ${PROJECT_SOURCE_DIR}/LICENSE ${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/pizza2-native)

if(PC2_BUILD_TESTS)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        add_test(NAME packaging_content_gate COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_content_gate.py)
    endif()
endif()
