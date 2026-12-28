find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Svg Concurrent LinguistTools)
set(CMAKE_AUTOMOC ON)

add_library(pc2_launcher STATIC
    startup.cpp saves.cpp settings_store.cpp art_download.cpp context.cpp diagnostics.cpp game_runner.cpp
    theme.cpp widgets.cpp import_wizard.cpp main_window.cpp
    play_page.cpp installation_page.cpp settings_pages.cpp art_rows.cpp opponents_page.cpp saves_page.cpp diagnostics_page.cpp
    # listed for moc
    art_download.h context.h settings_store.h game_runner.h import_wizard.h main_window.h)
target_link_libraries(pc2_launcher PUBLIC pc2_core pc2_installer pc2_llm Qt6::Widgets Qt6::Svg Qt6::Concurrent SDL3::SDL3)

file(GLOB launcher_art CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/art/*.svg)
qt_add_resources(pc2_launcher launcher_art PREFIX /art BASE ${CMAKE_CURRENT_SOURCE_DIR}/art FILES ${launcher_art})
qt_add_resources(pc2_launcher launcher_icon PREFIX /icon BASE ${CMAKE_CURRENT_SOURCE_DIR}/../../packaging/icon FILES ${CMAKE_CURRENT_SOURCE_DIR}/../../packaging/icon/pizza2-native.svg)
# After changing visible text: cmake --build <dir> --target update_translations
qt_add_translations(pc2_launcher
    TS_FILES i18n/pizza2-launcher_de.ts i18n/pizza2-launcher_tr.ts
    PLURALS_TS_FILE i18n/pizza2-launcher_en.ts
    RESOURCE_PREFIX /i18n
    LUPDATE_OPTIONS -locations none -no-obsolete)

add_executable(pizza2-launcher main.cpp)
target_link_libraries(pizza2-launcher PRIVATE pc2_launcher)
install(TARGETS pizza2-launcher RUNTIME DESTINATION bin)
