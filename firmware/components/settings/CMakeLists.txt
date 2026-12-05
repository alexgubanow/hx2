idf_component_register(SRCS "settings.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES probe
                       PRIV_REQUIRES nvs_flash)
