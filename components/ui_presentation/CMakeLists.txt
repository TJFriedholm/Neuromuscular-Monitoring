# Tyler's unchanged widget implementation/font assets, now owned by a
# presentation-only component. No clinical or simulated-device dependencies.
set(PRESENTATION_SRC ../ui/src/widgets.cpp monitor.cpp)
set(PRESENTATION_FONTS
    ../ui/fonts/plex_sans_32.c ../ui/fonts/plex_sans_32_semibold.c
    ../ui/fonts/plex_mono_32.c ../ui/fonts/plex_sans_46_medium.c
    ../ui/fonts/plex_sans_46_semibold.c ../ui/fonts/plex_mono_46_medium.c
    ../ui/fonts/plex_sans_77_bold.c ../ui/fonts/plex_mono_120_semibold.c
    ../ui/fonts/plex_mono_140_semibold.c)
if(ESP_PLATFORM)
    idf_component_register(SRCS ${PRESENTATION_SRC} ${PRESENTATION_FONTS}
                           INCLUDE_DIRS include REQUIRES lvgl__lvgl)
else()
    add_library(nmt_ui_presentation STATIC ${PRESENTATION_SRC} ${PRESENTATION_FONTS})
    target_include_directories(nmt_ui_presentation PUBLIC include)
    target_link_libraries(nmt_ui_presentation PUBLIC lvgl)
endif()
