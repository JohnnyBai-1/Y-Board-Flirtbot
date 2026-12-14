idf_component_register(
    SRCS "main.cpp"
    INCLUDE_DIRS "."
    REQUIRES
        espressif__arduino-esp32
        flirtbot_oled
        esp_driver_i2s
        esp_driver_usb_serial_jtag
        esp_http_server
        esp_wifi
        nvs_flash
        json
        vfs
        xiaozhi_ai
        espressif__esp-sr
        espressif__esp_audio_codec
        espressif__esp_audio_effects
        espressif__esp_codec_dev
        78__esp-ml307
        esp-wifi-connect
)
