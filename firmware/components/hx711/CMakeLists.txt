idf_component_register(SRCS "hx711.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_driver_gpio
                       PRIV_REQUIRES esp_hw_support esp_rom)
