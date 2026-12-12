# Used by ESP-IDF, when the library is added as a component.
# The Arduino component is added automatically, it's a dependency in idf_component.yml.
idf_component_register(
    SRCS "src/ES32D26PLC.cpp"
    INCLUDE_DIRS "src"
    PRIV_REQUIRES esp_wifi
)
