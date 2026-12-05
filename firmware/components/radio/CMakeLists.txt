idf_component_register(SRCS "radio.c" "app_service.c"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_common
                       PRIV_REQUIRES bt)
