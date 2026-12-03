# Only the explicitly opted-in standalone stimulating bench may require this.
# ESP-IDF discovers requirements for unused components too. Reject only if it
# actually selects this component for compilation, after early expansion.
if(NOT CMAKE_BUILD_EARLY_EXPANSION AND
   NOT "$ENV{NMT_CMAKE_ALLOW_STIMULATION}" STREQUAL "ON")
    message(FATAL_ERROR "shield_stimulation is forbidden in this application")
endif()
idf_component_register(
    SRCS "../shield/src/pulse_generator.cpp"
         "../shield/src/shield_stimulator.cpp"
    REQUIRES shield_acquisition esp_driver_rmt esp_driver_gpio
)
