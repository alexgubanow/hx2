idf_component_register(SRCS "display.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES u8g2 esp_driver_gpio
                       PRIV_REQUIRES esp_driver_i2c esp_driver_spi esp_rom)
