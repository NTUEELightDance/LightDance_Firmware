idf_component_register(
    SRC_DIRS "src"  
    INCLUDE_DIRS "include" "config"
    REQUIRES esp_driver_i2c esp_driver_gpio esp_driver_rmt
    PRIV_REQUIRES 
)