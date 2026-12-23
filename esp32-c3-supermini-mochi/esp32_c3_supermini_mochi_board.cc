#include "wifi_board.h"
#include "codecs/no_audio_codec.h"
#include "mochi_oled_display.h"
#include "system_reset.h"
#include "application.h"
#include "button.h"
#include "config.h"
#include "led/single_led.h"

#include <esp_log.h>
#include <esp_timer.h>
#include <driver/gpio.h>
#include <driver/i2c_master.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>

#ifdef SH1106
#include <esp_lcd_panel_sh1106.h>
#endif

#define TAG "Esp32C3SuperMiniMochi"

// Touch gesture timing (polled every 20ms)
static constexpr int kTouchPollMs = 20;
static constexpr int kLongPressTicks = 3000 / kTouchPollMs;  // 3.0 seconds hold -> Flappy Bird
static constexpr int kMultiTapWindowTicks = 380 / kTouchPollMs; // 380ms window for 1/2/3 taps

class Esp32C3SuperMiniMochiBoard : public WifiBoard {
private:
    i2c_master_bus_handle_t display_i2c_bus_ = nullptr;
    esp_lcd_panel_io_handle_t panel_io_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    MochiOledDisplay* mochi_display_ = nullptr;
    Display* display_ = nullptr;
    Button boot_button_;

    // TTP223 Touch Sensor gesture state
    esp_timer_handle_t touch_timer_ = nullptr;
    bool prev_touched_ = false;
    int hold_ticks_ = 0;
    bool long_press_handled_ = false;
    int tap_count_ = 0;
    int idle_since_release_ticks_ = 0;

    void InitializeDisplayI2c() {
        i2c_master_bus_config_t bus_config = {
            .i2c_port = (i2c_port_t)0,
            .sda_io_num = DISPLAY_SDA_PIN,
            .scl_io_num = DISPLAY_SCL_PIN,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .intr_priority = 0,
            .trans_queue_depth = 0,
            .flags = {
                .enable_internal_pullup = 1,
            },
        };
        ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &display_i2c_bus_));
    }

    void InitializeOledDisplay() {
        esp_lcd_panel_io_i2c_config_t io_config = {
            .dev_addr = 0x3C,
            .on_color_trans_done = nullptr,
            .user_ctx = nullptr,
            .control_phase_bytes = 1,
            .dc_bit_offset = 6,
            .lcd_cmd_bits = 8,
            .lcd_param_bits = 8,
            .flags = {
                .dc_low_on_data = 0,
                .disable_control_phase = 0,
            },
            .scl_speed_hz = 400 * 1000,
        };
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c_v2(display_i2c_bus_, &io_config, &panel_io_));

        ESP_LOGI(TAG, "Installing 1.3-inch OLED driver");
        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = -1;
        panel_config.bits_per_pixel = 1;

        esp_lcd_panel_ssd1306_config_t ssd1306_config = {
            .height = static_cast<uint8_t>(DISPLAY_HEIGHT),
        };
        panel_config.vendor_config = &ssd1306_config;

#ifdef SH1106
        ESP_ERROR_CHECK(esp_lcd_new_panel_sh1106(panel_io_, &panel_config, &panel_));
#else
        ESP_ERROR_CHECK(esp_lcd_new_panel_ssd1306(panel_io_, &panel_config, &panel_));
#endif

        ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_));
        if (esp_lcd_panel_init(panel_) != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize OLED display");
            display_ = new NoDisplay();
            return;
        }

        ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_, true));

        mochi_display_ = new MochiOledDisplay(
            panel_io_, panel_, DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
        display_ = mochi_display_;
    }

    void InitializeButtons() {
        // Onboard BOOT button (GPIO 9): click to toggle chat, or enter Wi-Fi setup during boot
        boot_button_.OnClick([this]() {
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            if (mochi_display_ != nullptr &&
                mochi_display_->GetMode() != MochiDisplayMode::MOCHI_FACE) {
                mochi_display_->ExitToMochiMode();
            }
            app.ToggleChatState();
        });
    }

    void InitializeTouchSensor() {
        gpio_config_t io_conf = {};
        io_conf.pin_bit_mask = (1ULL << TOUCH_SENSOR_GPIO);
        io_conf.mode = GPIO_MODE_INPUT;
        io_conf.pull_down_en = TOUCH_SENSOR_ACTIVE_HIGH ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE;
        io_conf.pull_up_en = TOUCH_SENSOR_ACTIVE_HIGH ? GPIO_PULLUP_DISABLE : GPIO_PULLUP_ENABLE;
        io_conf.intr_type = GPIO_INTR_DISABLE;
        ESP_ERROR_CHECK(gpio_config(&io_conf));

        esp_timer_create_args_t timer_args = {
            .callback = &Esp32C3SuperMiniMochiBoard::TouchPollCb,
            .arg = this,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "touch_gesture",
            .skip_unhandled_events = true,
        };
        ESP_ERROR_CHECK(esp_timer_create(&timer_args, &touch_timer_));
        ESP_ERROR_CHECK(esp_timer_start_periodic(touch_timer_, kTouchPollMs * 1000));
        ESP_LOGI(TAG, "TTP223 Touch Sensor initialized on GPIO %d", TOUCH_SENSOR_GPIO);
    }

    static void TouchPollCb(void* arg) {
        auto* self = static_cast<Esp32C3SuperMiniMochiBoard*>(arg);
        self->PollTouchGesture();
    }

    void PollTouchGesture() {
        int raw = gpio_get_level(TOUCH_SENSOR_GPIO);
        bool touched = TOUCH_SENSOR_ACTIVE_HIGH ? (raw == 1) : (raw == 0);

        if (touched) {
            if (!prev_touched_) {
                // Rising edge (finger just touched)
                hold_ticks_ = 0;
                long_press_handled_ = false;
                idle_since_release_ticks_ = 0;

                // Instant zero-lag jump while inside Flappy Bird game
                if (mochi_display_ != nullptr &&
                    mochi_display_->GetMode() == MochiDisplayMode::FLAPPY_BIRD) {
                    Application::GetInstance().Schedule([this]() {
                        if (mochi_display_ != nullptr) {
                            mochi_display_->FlappyJump();
                        }
                    });
                }
            } else {
                hold_ticks_++;
                // 3-second hold -> Enter/Exit Flappy Bird game
                if (!long_press_handled_ && hold_ticks_ >= kLongPressTicks) {
                    long_press_handled_ = true;
                    tap_count_ = 0;
                    Application::GetInstance().Schedule([this]() {
                        if (mochi_display_ != nullptr) {
                            ESP_LOGI(TAG, "Touch 3s hold -> Toggle Flappy Bird");
                            mochi_display_->StartFlappyBird();
                        }
                    });
                }
            }
        } else {
            if (prev_touched_) {
                // Finger released
                if (!long_press_handled_) {
                    // Ignore short taps for multi-tap dispatch when actively playing Flappy Bird
                    if (mochi_display_ == nullptr ||
                        mochi_display_->GetMode() != MochiDisplayMode::FLAPPY_BIRD) {
                        tap_count_++;
                        idle_since_release_ticks_ = 0;
                    }
                }
                hold_ticks_ = 0;
            } else if (tap_count_ > 0) {
                idle_since_release_ticks_++;
                if (idle_since_release_ticks_ >= kMultiTapWindowTicks) {
                    int taps = tap_count_;
                    tap_count_ = 0;
                    idle_since_release_ticks_ = 0;
                    DispatchTouchTaps(taps);
                }
            }
        }

        prev_touched_ = touched;
    }

    void DispatchTouchTaps(int taps) {
        Application::GetInstance().Schedule([this, taps]() {
            if (mochi_display_ == nullptr) {
                return;
            }
            auto& app = Application::GetInstance();
            auto mode = mochi_display_->GetMode();

            if (taps == 1) {
                if (mode == MochiDisplayMode::COUNTDOWN_20M) {
                    ESP_LOGI(TAG, "Touch 1-tap -> Pause/Resume 20m Countdown");
                    mochi_display_->ToggleCountdownPause();
                } else {
                    ESP_LOGI(TAG, "Touch 1-tap -> Switch to Listening Mode");
                    app.ToggleChatState();
                }
            } else if (taps == 2) {
                if (mode == MochiDisplayMode::COUNTDOWN_20M) {
                    ESP_LOGI(TAG, "Touch 2-tap -> Exit Countdown to Mochi Mode");
                    mochi_display_->ExitToMochiMode();
                } else {
                    ESP_LOGI(TAG, "Touch 2-tap -> Cycle Next Mochi Emoji");
                    mochi_display_->CycleNextEmoji();
                }
            } else if (taps >= 3) {
                ESP_LOGI(TAG, "Touch 3-tap -> Toggle 20-Minute Countdown");
                mochi_display_->StartCountdown20Min();
            }
        });
    }

public:
    Esp32C3SuperMiniMochiBoard()
        : boot_button_(BOOT_BUTTON_GPIO) {
        InitializeDisplayI2c();
        InitializeOledDisplay();
        InitializeButtons();
        InitializeTouchSensor();
    }

    ~Esp32C3SuperMiniMochiBoard() {
        if (touch_timer_ != nullptr) {
            esp_timer_stop(touch_timer_);
            esp_timer_delete(touch_timer_);
            touch_timer_ = nullptr;
        }
    }

    Led* GetLed() override {
        static SingleLed led(BUILTIN_LED_GPIO);
        return &led;
    }

    AudioCodec* GetAudioCodec() override {
        static NoAudioCodecDuplex audio_codec(
            AUDIO_INPUT_SAMPLE_RATE,
            AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_GPIO_BCLK,
            AUDIO_I2S_GPIO_WS,
            AUDIO_I2S_GPIO_DOUT,
            AUDIO_I2S_GPIO_DIN);
        return &audio_codec;
    }

    Display* GetDisplay() override {
        return display_;
    }
};

DECLARE_BOARD(Esp32C3SuperMiniMochiBoard);
