file(GLOB OLED_SRCS
    "Adafruit_SSD1306/*.cpp"
    "Adafruit-GFX-Library/src/*.cpp"
    "Adafruit_BusIO/*.cpp"
)

idf_component_register(
    SRCS ${OLED_SRCS}
    INCLUDE_DIRS
        "Adafruit_SSD1306"
        "Adafruit-GFX-Library/src"
        "Adafruit_BusIO"
    REQUIRES
        espressif__arduino-esp32
)