#ifndef _MOCHI_OLED_DISPLAY_H_
#define _MOCHI_OLED_DISPLAY_H_

#include "display/oled_display.h"
#include <lvgl.h>
#include <cstdint>

enum class MochiMood {
    NEUTRAL = 0,
    HAPPY,
    LAUGHING,
    WINKING,
    LOVING,
    SURPRISED,
    THINKING,
    ANGRY,
    SAD,
    CRYING,
    COOL,
    SLEEPY,
    EMBARRASSED,
    SILLY,
    CONFUSED,
    COUNT
};

enum class MochiDisplayMode {
    MOCHI_FACE,
    COUNTDOWN_20M,
    FLAPPY_BIRD
};

class MochiOledDisplay : public OledDisplay {
public:
    MochiOledDisplay(esp_lcd_panel_io_handle_t panel_io,
                     esp_lcd_panel_handle_t panel,
                     int width,
                     int height,
                     bool mirror_x,
                     bool mirror_y);
    ~MochiOledDisplay() override;

    void SetEmotion(const char* emotion) override;

    // Touch-controlled feature APIs
    void CycleNextEmoji();
    void StartCountdown20Min();
    void ToggleCountdownPause();
    void StartFlappyBird();
    void FlappyJump();
    void ExitToMochiMode();

    MochiDisplayMode GetMode() const { return mode_; }

private:
    void SetupMochiUI();
    void SetupCountdownUI();
    void SetupFlappyUI();
    void SwitchVisibleLayer();

    void ApplyMoodGeometry(bool blinking, int look_x, int bounce_y);
    void UpdateCountdownUI();
    void ResetFlappyGame();
    void StepFlappyGame();
    MochiMood ParseEmotion(const char* emotion) const;
    static void AnimationTimerCb(lv_timer_t* timer);

    MochiDisplayMode mode_ = MochiDisplayMode::MOCHI_FACE;

    // --- Layer 1: Mochi Face (lower 48px) ---
    lv_obj_t* mochi_root_ = nullptr;
    lv_obj_t* left_eye_ = nullptr;
    lv_obj_t* right_eye_ = nullptr;
    lv_obj_t* left_mask_ = nullptr;
    lv_obj_t* right_mask_ = nullptr;
    lv_obj_t* mouth_ = nullptr;
    lv_obj_t* accent_label_ = nullptr;
    lv_obj_t* tear_left_ = nullptr;
    lv_obj_t* tear_right_ = nullptr;

    // --- Layer 2: 20-Minute Countdown Timer ---
    lv_obj_t* countdown_root_ = nullptr;
    lv_obj_t* countdown_title_ = nullptr;
    lv_obj_t* countdown_time_label_ = nullptr;
    lv_obj_t* countdown_bar_ = nullptr;
    int countdown_remaining_sec_ = 20 * 60;
    bool countdown_paused_ = false;
    uint32_t countdown_subtick_ = 0;

    // --- Layer 3: Simple Flappy Bird Game ---
    lv_obj_t* flappy_root_ = nullptr;
    lv_obj_t* flappy_bird_ = nullptr;
    lv_obj_t* flappy_pipe_top_[2] = {nullptr, nullptr};
    lv_obj_t* flappy_pipe_bot_[2] = {nullptr, nullptr};
    lv_obj_t* flappy_score_label_ = nullptr;
    lv_obj_t* flappy_msg_label_ = nullptr;

    float bird_y_ = 20.0f;
    float bird_vy_ = 0.0f;
    int pipe_x_[2] = {128, 196};
    int pipe_gap_y_[2] = {12, 18};
    bool pipe_scored_[2] = {false, false};
    int flappy_score_ = 0;
    int flappy_best_ = 0;
    bool flappy_game_over_ = false;

    // --- Shared Animation Timer & Mochi State ---
    lv_timer_t* anim_timer_ = nullptr;
    MochiMood current_mood_ = MochiMood::NEUTRAL;
    uint32_t tick_count_ = 0;
    uint32_t next_blink_tick_ = 45;
    bool is_blinking_ = false;
    int look_offset_x_ = 0;
    int tear_y_offset_ = 0;
};

#endif // _MOCHI_OLED_DISPLAY_H_
