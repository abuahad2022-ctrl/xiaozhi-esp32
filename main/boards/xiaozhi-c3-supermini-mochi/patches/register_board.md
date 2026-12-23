# Manual Board Registration (Only Needed for Local ESP-IDF Builds)

If you use `.github/workflows/build-c3-mochi.yml` on GitHub Actions, these two edits are applied **automatically**.

## 1. `main/Kconfig.projbuild`
Inside `choice BOARD_TYPE`, before `endchoice`:

```kconfig
    config BOARD_TYPE_ESP32_C3_SUPERMINI_MOCHI
        bool "ESP32-C3 Super Mini + 1.3in SH1106 OLED (Mochi Eyes + Touch)"
        depends on IDF_TARGET_ESP32C3
```

## 2. `main/CMakeLists.txt`
Inside the `BOARD_TYPE` `if/elseif` chain:

```cmake
elseif(CONFIG_BOARD_TYPE_ESP32_C3_SUPERMINI_MOCHI)
    set(BOARD_TYPE "esp32-c3-supermini-mochi")
```
