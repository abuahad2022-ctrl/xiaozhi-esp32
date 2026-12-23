#include "mochi_oled_display.h"

#include <esp_log.h>
#include <esp_random.h>
#include <cstdio>
#include <cstring>

#define TAG "MochiOledDisplay"

// 128x64 monochrome OLED layout:
// Top 16px: Xiaozhi status bar (Wi-Fi / state / battery)
// Bottom 48px (y = 16..63): Mochi Face / 20m Countdown / Flappy Bird
static constexpr int kStatusBarHeight = 16;
static constexpr int kAreaHeight = 48;
static constexpr int kLeftEyeBaseX = 28;
static constexpr int kRightEyeBaseX = 76;
static constexpr int kEyeBaseY = 10;
static constexpr int kEyeW = 24;
static constexpr int kEyeH = 26;

// Flappy Bird tuning (50ms tick = 20 FPS)
static constexpr int kBirdX = 24;
static constexpr int kBirdSize = 6;
static constexpr int kPipeWidth = 12;
static constexpr int kPipeGap = 20;
static constexpr float kGravity = 0.55f;
static constexpr float kJumpVelocity = -3.1f;

static void StyleWhiteBox(lv_obj_t* obj, int radius) {
    lv_obj_set_style_bg_color(obj, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
}

static void StyleBlackBox(lv_obj_t* obj, int radius) {
    lv_obj_set_style_bg_color(obj, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
}

MochiOledDisplay::MochiOledDisplay(esp_lcd_panel_io_handle_t panel_io,
                                   esp_lcd_panel_handle_t panel,
                                   int width,
                                   int height,
                                   bool mirror_x,
                                   bool mirror_y)
    : OledDisplay(panel_io, panel, width, height, mirror_x, mirror_y) {
    SetupMochiUI();
    SetupCountdownUI();
    SetupFlappyUI();
    SwitchVisibleLayer();

    // 50ms timer (20 FPS): smooth for Mochi blink/bounce, 1s timer & Flappy Bird
    DisplayLockGuard lock(this);
    anim_timer_ = lv_timer_create(AnimationTimerCb, 50, this);
    ESP_LOGI(TAG, "Mochi OLED UI + Countdown + Flappy Bird initialized (%dx%d)", width_, height_);
}

MochiOledDisplay::~MochiOledDisplay() {
    DisplayLockGuard lock(this);
    if (anim_timer_ != nullptr) {
        lv_timer_delete(anim_timer_);
        anim_timer_ = nullptr;
    }
    if (mochi_root_ != nullptr) {
        lv_obj_delete(mochi_root_);
        mochi_root_ = nullptr;
    }
    if (countdown_root_ != nullptr) {
        lv_obj_delete(countdown_root_);
        countdown_root_ = nullptr;
    }
    if (flappy_root_ != nullptr) {
        lv_obj_delete(flappy_root_);
        flappy_root_ = nullptr;
    }
}

void MochiOledDisplay::SetupMochiUI() {
    DisplayLockGuard lock(this);

    lv_obj_t* scr = lv_screen_active();
    mochi_root_ = lv_obj_create(scr);
    lv_obj_set_pos(mochi_root_, 0, kStatusBarHeight);
    lv_obj_set_size(mochi_root_, width_, height_ - kStatusBarHeight);
    StyleBlackBox(mochi_root_, 0);
    lv_obj_clear_flag(mochi_root_, LV_OBJ_FLAG_SCROLLABLE);

    left_eye_ = lv_obj_create(mochi_root_);
    right_eye_ = lv_obj_create(mochi_root_);
    StyleWhiteBox(left_eye_, 8);
    StyleWhiteBox(right_eye_, 8);

    left_mask_ = lv_obj_create(mochi_root_);
    right_mask_ = lv_obj_create(mochi_root_);
    StyleBlackBox(left_mask_, 8);
    StyleBlackBox(right_mask_, 8);
    lv_obj_add_flag(left_mask_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(right_mask_, LV_OBJ_FLAG_HIDDEN);

    mouth_ = lv_obj_create(mochi_root_);
    StyleWhiteBox(mouth_, 4);
    lv_obj_add_flag(mouth_, LV_OBJ_FLAG_HIDDEN);

    tear_left_ = lv_obj_create(mochi_root_);
    tear_right_ = lv_obj_create(mochi_root_);
    StyleWhiteBox(tear_left_, 2);
    StyleWhiteBox(tear_right_, 2);
    lv_obj_set_size(tear_left_, 4, 7);
    lv_obj_set_size(tear_right_, 4, 7);
    lv_obj_add_flag(tear_left_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(tear_right_, LV_OBJ_FLAG_HIDDEN);

    accent_label_ = lv_label_create(mochi_root_);
    lv_obj_set_style_text_color(accent_label_, lv_color_white(), 0);
    lv_label_set_text(accent_label_, "");
    lv_obj_add_flag(accent_label_, LV_OBJ_FLAG_HIDDEN);

    ApplyMoodGeometry(false, 0, 0);
}

void MochiOledDisplay::SetupCountdownUI() {
    DisplayLockGuard lock(this);

    lv_obj_t* scr = lv_screen_active();
    countdown_root_ = lv_obj_create(scr);
    lv_obj_set_pos(countdown_root_, 0, kStatusBarHeight);
    lv_obj_set_size(countdown_root_, width_, height_ - kStatusBarHeight);
    StyleBlackBox(countdown_root_, 0);
    lv_obj_clear_flag(countdown_root_, LV_OBJ_FLAG_SCROLLABLE);

    countdown_title_ = lv_label_create(countdown_root_);
    lv_obj_set_style_text_color(countdown_title_, lv_color_white(), 0);
    lv_label_set_text(countdown_title_, "TIMER 20M");
    lv_obj_align(countdown_title_, LV_ALIGN_TOP_MID, 0, 2);

    countdown_time_label_ = lv_label_create(countdown_root_);
    lv_obj_set_style_text_color(countdown_time_label_, lv_color_white(), 0);
    lv_label_set_text(countdown_time_label_, "20:00");
    lv_obj_align(countdown_time_label_, LV_ALIGN_CENTER, 0, 0);

    countdown_bar_ = lv_bar_create(countdown_root_);
    lv_obj_set_size(countdown_bar_, width_ - 16, 6);
    lv_obj_align(countdown_bar_, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_bar_set_range(countdown_bar_, 0, 20 * 60);
    lv_bar_set_value(countdown_bar_, 20 * 60, LV_ANIM_OFF);
    lv_obj_set_style_border_color(countdown_bar_, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_border_width(countdown_bar_, 1, LV_PART_MAIN);
    lv_obj_set_style_bg_color(countdown_bar_, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(countdown_bar_, lv_color_white(), LV_PART_INDICATOR);

    lv_obj_add_flag(countdown_root_, LV_OBJ_FLAG_HIDDEN);
}

void MochiOledDisplay::SetupFlappyUI() {
    DisplayLockGuard lock(this);

    lv_obj_t* scr = lv_screen_active();
    flappy_root_ = lv_obj_create(scr);
    lv_obj_set_pos(flappy_root_, 0, kStatusBarHeight);
    lv_obj_set_size(flappy_root_, width_, height_ - kStatusBarHeight);
    StyleBlackBox(flappy_root_, 0);
    lv_obj_clear_flag(flappy_root_, LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < 2; i++) {
        flappy_pipe_top_[i] = lv_obj_create(flappy_root_);
        flappy_pipe_bot_[i] = lv_obj_create(flappy_root_);
        StyleWhiteBox(flappy_pipe_top_[i], 1);
        StyleWhiteBox(flappy_pipe_bot_[i], 1);
    }

    flappy_bird_ = lv_obj_create(flappy_root_);
    StyleWhiteBox(flappy_bird_, 3);
    lv_obj_set_size(flappy_bird_, kBirdSize, kBirdSize);

    flappy_score_label_ = lv_label_create(flappy_root_);
    lv_obj_set_style_text_color(flappy_score_label_, lv_color_white(), 0);
    lv_label_set_text(flappy_score_label_, "0");
    lv_obj_align(flappy_score_label_, LV_ALIGN_TOP_RIGHT, -4, 1);

    flappy_msg_label_ = lv_label_create(flappy_root_);
    lv_obj_set_style_text_color(flappy_msg_label_, lv_color_white(), 0);
    lv_obj_set_style_bg_color(flappy_msg_label_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(flappy_msg_label_, LV_OPA_COVER, 0);
    lv_label_set_text(flappy_msg_label_, "");
    lv_obj_align(flappy_msg_label_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(flappy_msg_label_, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_flag(flappy_root_, LV_OBJ_FLAG_HIDDEN);
}

void MochiOledDisplay::SwitchVisibleLayer() {
    DisplayLockGuard lock(this);
    lv_obj_add_flag(mochi_root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(countdown_root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(flappy_root_, LV_OBJ_FLAG_HIDDEN);

    if (mode_ == MochiDisplayMode::MOCHI_FACE) {
        lv_obj_clear_flag(mochi_root_, LV_OBJ_FLAG_HIDDEN);
    } else if (mode_ == MochiDisplayMode::COUNTDOWN_20M) {
        lv_obj_clear_flag(countdown_root_, LV_OBJ_FLAG_HIDDEN);
    } else if (mode_ == MochiDisplayMode::FLAPPY_BIRD) {
        lv_obj_clear_flag(flappy_root_, LV_OBJ_FLAG_HIDDEN);
    }
}

void MochiOledDisplay::CycleNextEmoji() {
    DisplayLockGuard lock(this);
    mode_ = MochiDisplayMode::MOCHI_FACE;
    SwitchVisibleLayer();

    int next = (static_cast<int>(current_mood_) + 1) % static_cast<int>(MochiMood::COUNT);
    current_mood_ = static_cast<MochiMood>(next);
    is_blinking_ = false;
    look_offset_x_ = 0;
    tear_y_offset_ = 0;
    ApplyMoodGeometry(false, 0, 0);
}

void MochiOledDisplay::StartCountdown20Min() {
    DisplayLockGuard lock(this);
    if (mode_ == MochiDisplayMode::COUNTDOWN_20M) {
        // Triple-tap again exits timer back to Mochi face
        mode_ = MochiDisplayMode::MOCHI_FACE;
        SwitchVisibleLayer();
        return;
    }
    mode_ = MochiDisplayMode::COUNTDOWN_20M;
    countdown_remaining_sec_ = 20 * 60;
    countdown_paused_ = false;
    countdown_subtick_ = 0;
    SwitchVisibleLayer();
    UpdateCountdownUI();
}

void MochiOledDisplay::ToggleCountdownPause() {
    DisplayLockGuard lock(this);
    if (mode_ != MochiDisplayMode::COUNTDOWN_20M) {
        return;
    }
    if (countdown_remaining_sec_ <= 0) {
        countdown_remaining_sec_ = 20 * 60;
        countdown_paused_ = false;
    } else {
        countdown_paused_ = !countdown_paused_;
    }
    UpdateCountdownUI();
}

void MochiOledDisplay::StartFlappyBird() {
    DisplayLockGuard lock(this);
    if (mode_ == MochiDisplayMode::FLAPPY_BIRD) {
        // Holding 3 seconds while playing exits back to Mochi face
        mode_ = MochiDisplayMode::MOCHI_FACE;
        SwitchVisibleLayer();
        return;
    }
    mode_ = MochiDisplayMode::FLAPPY_BIRD;
    SwitchVisibleLayer();
    ResetFlappyGame();
}

void MochiOledDisplay::FlappyJump() {
    DisplayLockGuard lock(this);
    if (mode_ != MochiDisplayMode::FLAPPY_BIRD) {
        return;
    }
    if (flappy_game_over_) {
        ResetFlappyGame();
        return;
    }
    bird_vy_ = kJumpVelocity;
}

void MochiOledDisplay::ExitToMochiMode() {
    DisplayLockGuard lock(this);
    mode_ = MochiDisplayMode::MOCHI_FACE;
    SwitchVisibleLayer();
    ApplyMoodGeometry(false, 0, 0);
}

void MochiOledDisplay::UpdateCountdownUI() {
    int mins = countdown_remaining_sec_ / 60;
    int secs = countdown_remaining_sec_ % 60;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", mins, secs);
    lv_label_set_text(countdown_time_label_, buf);
    lv_bar_set_value(countdown_bar_, countdown_remaining_sec_, LV_ANIM_OFF);

    if (countdown_remaining_sec_ <= 0) {
        lv_label_set_text(countdown_title_, "TIME UP!");
    } else if (countdown_paused_) {
        lv_label_set_text(countdown_title_, "PAUSED");
    } else {
        lv_label_set_text(countdown_title_, "TIMER 20M");
    }
}

void MochiOledDisplay::ResetFlappyGame() {
    bird_y_ = kAreaHeight / 2.0f - kBirdSize / 2.0f;
    bird_vy_ = 0.0f;
    pipe_x_[0] = width_ + 10;
    pipe_x_[1] = width_ + 10 + 68;
    pipe_gap_y_[0] = 8 + (esp_random() % 18);
    pipe_gap_y_[1] = 8 + (esp_random() % 18);
    pipe_scored_[0] = false;
    pipe_scored_[1] = false;
    flappy_score_ = 0;
    flappy_game_over_ = false;
    lv_label_set_text(flappy_score_label_, "0");
    lv_obj_add_flag(flappy_msg_label_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(flappy_bird_, kBirdX, static_cast<int>(bird_y_));
}

void MochiOledDisplay::StepFlappyGame() {
    if (flappy_game_over_) {
        return;
    }

    // Bird physics
    bird_vy_ += kGravity;
    if (bird_vy_ > 4.0f) {
        bird_vy_ = 4.0f;
    }
    bird_y_ += bird_vy_;

    // Floor & ceiling bounds
    if (bird_y_ < 0.0f) {
        bird_y_ = 0.0f;
        bird_vy_ = 0.0f;
    }
    if (bird_y_ + kBirdSize >= kAreaHeight) {
        bird_y_ = kAreaHeight - kBirdSize;
        flappy_game_over_ = true;
    }

    lv_obj_set_pos(flappy_bird_, kBirdX, static_cast<int>(bird_y_));

    // Move pipes & check collisions
    for (int i = 0; i < 2; i++) {
        pipe_x_[i] -= 2;
        if (pipe_x_[i] + kPipeWidth < 0) {
            pipe_x_[i] = width_ + 8;
            pipe_gap_y_[i] = 6 + (esp_random() % 20);
            pipe_scored_[i] = false;
        }

        int top_h = pipe_gap_y_[i];
        int bot_y = pipe_gap_y_[i] + kPipeGap;
        int bot_h = kAreaHeight - bot_y;
        if (bot_h < 2) {
            bot_h = 2;
        }

        lv_obj_set_pos(flappy_pipe_top_[i], pipe_x_[i], 0);
        lv_obj_set_size(flappy_pipe_top_[i], kPipeWidth, top_h);
        lv_obj_set_pos(flappy_pipe_bot_[i], pipe_x_[i], bot_y);
        lv_obj_set_size(flappy_pipe_bot_[i], kPipeWidth, bot_h);

        // Score when bird passes pipe
        if (!pipe_scored_[i] && (pipe_x_[i] + kPipeWidth < kBirdX)) {
            pipe_scored_[i] = true;
            flappy_score_++;
            if (flappy_score_ > flappy_best_) {
                flappy_best_ = flappy_score_;
            }
            char sbuf[12];
            std::snprintf(sbuf, sizeof(sbuf), "%d", flappy_score_);
            lv_label_set_text(flappy_score_label_, sbuf);
        }

        // AABB collision check
        bool hit_x = (kBirdX + kBirdSize > pipe_x_[i]) && (kBirdX < pipe_x_[i] + kPipeWidth);
        bool hit_y = (bird_y_ < top_h) || (bird_y_ + kBirdSize > bot_y);
        if (hit_x && hit_y) {
            flappy_game_over_ = true;
        }
    }

    if (flappy_game_over_) {
        char msg[32];
        std::snprintf(msg, sizeof(msg), "OVER S:%d B:%d", flappy_score_, flappy_best_);
        lv_label_set_text(flappy_msg_label_, msg);
        lv_obj_clear_flag(flappy_msg_label_, LV_OBJ_FLAG_HIDDEN);
    }
}

MochiMood MochiOledDisplay::ParseEmotion(const char* emotion) const {
    if (emotion == nullptr) {
        return MochiMood::NEUTRAL;
    }
    if (std::strcmp(emotion, "happy") == 0 ||
        std::strcmp(emotion, "relaxed") == 0 ||
        std::strcmp(emotion, "confident") == 0) {
        return MochiMood::HAPPY;
    }
    if (std::strcmp(emotion, "laughing") == 0 ||
        std::strcmp(emotion, "funny") == 0) {
        return MochiMood::LAUGHING;
    }
    if (std::strcmp(emotion, "sad") == 0) {
        return MochiMood::SAD;
    }
    if (std::strcmp(emotion, "crying") == 0) {
        return MochiMood::CRYING;
    }
    if (std::strcmp(emotion, "angry") == 0) {
        return MochiMood::ANGRY;
    }
    if (std::strcmp(emotion, "loving") == 0 ||
        std::strcmp(emotion, "kissy") == 0) {
        return MochiMood::LOVING;
    }
    if (std::strcmp(emotion, "embarrassed") == 0) {
        return MochiMood::EMBARRASSED;
    }
    if (std::strcmp(emotion, "surprised") == 0 ||
        std::strcmp(emotion, "shocked") == 0) {
        return MochiMood::SURPRISED;
    }
    if (std::strcmp(emotion, "thinking") == 0) {
        return MochiMood::THINKING;
    }
    if (std::strcmp(emotion, "confused") == 0) {
        return MochiMood::CONFUSED;
    }
    if (std::strcmp(emotion, "winking") == 0) {
        return MochiMood::WINKING;
    }
    if (std::strcmp(emotion, "cool") == 0) {
        return MochiMood::COOL;
    }
    if (std::strcmp(emotion, "sleepy") == 0) {
        return MochiMood::SLEEPY;
    }
    if (std::strcmp(emotion, "silly") == 0 ||
        std::strcmp(emotion, "delicious") == 0) {
        return MochiMood::SILLY;
    }
    return MochiMood::NEUTRAL;
}

void MochiOledDisplay::SetEmotion(const char* emotion) {
    OledDisplay::SetEmotion(emotion);

    DisplayLockGuard lock(this);
    current_mood_ = ParseEmotion(emotion);
    is_blinking_ = false;
    look_offset_x_ = 0;
    tear_y_offset_ = 0;
    if (mode_ == MochiDisplayMode::MOCHI_FACE) {
        ApplyMoodGeometry(false, 0, 0);
    }
}

void MochiOledDisplay::ApplyMoodGeometry(bool blinking, int look_x, int bounce_y) {
    if (mochi_root_ == nullptr) {
        return;
    }

    lv_obj_add_flag(left_mask_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(right_mask_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(mouth_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(tear_left_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(tear_right_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(accent_label_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(left_eye_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(right_eye_, LV_OBJ_FLAG_HIDDEN);

    int lx = kLeftEyeBaseX + look_x;
    int rx = kRightEyeBaseX + look_x;
    int y = kEyeBaseY + bounce_y;

    if (blinking) {
        lv_obj_set_style_radius(left_eye_, 2, 0);
        lv_obj_set_style_radius(right_eye_, 2, 0);
        lv_obj_set_size(left_eye_, kEyeW, 4);
        lv_obj_set_size(right_eye_, kEyeW, 4);
        lv_obj_set_pos(left_eye_, lx, y + kEyeH / 2 - 2);
        lv_obj_set_pos(right_eye_, rx, y + kEyeH / 2 - 2);
        return;
    }

    switch (current_mood_) {
        case MochiMood::NEUTRAL:
        case MochiMood::COUNT: {
            lv_obj_set_style_radius(left_eye_, 8, 0);
            lv_obj_set_style_radius(right_eye_, 8, 0);
            lv_obj_set_size(left_eye_, kEyeW, kEyeH);
            lv_obj_set_size(right_eye_, kEyeW, kEyeH);
            lv_obj_set_pos(left_eye_, lx, y);
            lv_obj_set_pos(right_eye_, rx, y);
            break;
        }
        case MochiMood::HAPPY: {
            lv_obj_set_style_radius(left_eye_, 12, 0);
            lv_obj_set_style_radius(right_eye_, 12, 0);
            lv_obj_set_size(left_eye_, kEyeW + 2, 22);
            lv_obj_set_size(right_eye_, kEyeW + 2, 22);
            lv_obj_set_pos(left_eye_, lx - 1, y + 2);
            lv_obj_set_pos(right_eye_, rx - 1, y + 2);

            lv_obj_clear_flag(left_mask_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(right_mask_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_radius(left_mask_, 10, 0);
            lv_obj_set_style_radius(right_mask_, 10, 0);
            lv_obj_set_size(left_mask_, kEyeW - 4, 18);
            lv_obj_set_size(right_mask_, kEyeW - 4, 18);
            lv_obj_set_pos(left_mask_, lx + 2, y + 12);
            lv_obj_set_pos(right_mask_, rx + 2, y + 12);
            break;
        }
        case MochiMood::LAUGHING: {
            lv_obj_add_flag(left_eye_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(right_eye_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(accent_label_, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(accent_label_, ">    <");
            lv_obj_set_pos(accent_label_, 42, y + 6);

            lv_obj_clear_flag(mouth_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_radius(mouth_, 6, 0);
            lv_obj_set_size(mouth_, 14, 8);
            lv_obj_set_pos(mouth_, 57, y + 24);
            break;
        }
        case MochiMood::WINKING: {
            lv_obj_set_style_radius(left_eye_, 8, 0);
            lv_obj_set_size(left_eye_, kEyeW, kEyeH);
            lv_obj_set_pos(left_eye_, lx, y);

            lv_obj_set_style_radius(right_eye_, 3, 0);
            lv_obj_set_size(right_eye_, kEyeW, 5);
            lv_obj_set_pos(right_eye_, rx, y + 11);

            lv_obj_clear_flag(mouth_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_radius(mouth_, 3, 0);
            lv_obj_set_size(mouth_, 10, 4);
            lv_obj_set_pos(mouth_, 59, y + 28);
            break;
        }
        case MochiMood::LOVING: {
            lv_obj_set_style_radius(left_eye_, 10, 0);
            lv_obj_set_style_radius(right_eye_, 10, 0);
            lv_obj_set_size(left_eye_, kEyeW, kEyeH);
            lv_obj_set_size(right_eye_, kEyeW, kEyeH);
            lv_obj_set_pos(left_eye_, lx - 2, y);
            lv_obj_set_pos(right_eye_, rx + 2, y);

            lv_obj_clear_flag(left_mask_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(right_mask_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_radius(left_mask_, 3, 0);
            lv_obj_set_style_radius(right_mask_, 3, 0);
            lv_obj_set_size(left_mask_, 6, 6);
            lv_obj_set_size(right_mask_, 6, 6);
            lv_obj_set_pos(left_mask_, lx + 3, y + 5);
            lv_obj_set_pos(right_mask_, rx + 7, y + 5);

            lv_obj_clear_flag(accent_label_, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(accent_label_, "<3");
            lv_obj_set_pos(accent_label_, 57, y + 18);
            break;
        }
        case MochiMood::SAD:
        case MochiMood::CRYING: {
            lv_obj_set_style_radius(left_eye_, 7, 0);
            lv_obj_set_style_radius(right_eye_, 7, 0);
            lv_obj_set_size(left_eye_, kEyeW, 18);
            lv_obj_set_size(right_eye_, kEyeW, 18);
            lv_obj_set_pos(left_eye_, lx, y + 8);
            lv_obj_set_pos(right_eye_, rx, y + 8);

            lv_obj_clear_flag(left_mask_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(right_mask_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_radius(left_mask_, 4, 0);
            lv_obj_set_style_radius(right_mask_, 4, 0);
            lv_obj_set_size(left_mask_, 14, 8);
            lv_obj_set_size(right_mask_, 14, 8);
            lv_obj_set_pos(left_mask_, lx - 2, y + 4);
            lv_obj_set_pos(right_mask_, rx + kEyeW - 12, y + 4);

            if (current_mood_ == MochiMood::CRYING) {
                lv_obj_clear_flag(tear_left_, LV_OBJ_FLAG_HIDDEN);
                lv_obj_clear_flag(tear_right_, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_pos(tear_left_, lx + 4, y + 26 + tear_y_offset_);
                lv_obj_set_pos(tear_right_, rx + kEyeW - 8, y + 26 + tear_y_offset_);
            }
            break;
        }
        case MochiMood::ANGRY: {
            lv_obj_set_style_radius(left_eye_, 5, 0);
            lv_obj_set_style_radius(right_eye_, 5, 0);
            lv_obj_set_size(left_eye_, kEyeW, 22);
            lv_obj_set_size(right_eye_, kEyeW, 22);
            lv_obj_set_pos(left_eye_, lx, y + 4);
            lv_obj_set_pos(right_eye_, rx, y + 4);

            lv_obj_clear_flag(left_mask_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(right_mask_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_radius(left_mask_, 2, 0);
            lv_obj_set_style_radius(right_mask_, 2, 0);
            lv_obj_set_size(left_mask_, 16, 10);
            lv_obj_set_size(right_mask_, 16, 10);
            lv_obj_set_pos(left_mask_, lx + 10, y);
            lv_obj_set_pos(right_mask_, rx - 2, y);
            break;
        }
        case MochiMood::SURPRISED: {
            lv_obj_set_style_radius(left_eye_, 14, 0);
            lv_obj_set_style_radius(right_eye_, 14, 0);
            lv_obj_set_size(left_eye_, 26, 28);
            lv_obj_set_size(right_eye_, 26, 28);
            lv_obj_set_pos(left_eye_, lx - 1, y - 2);
            lv_obj_set_pos(right_eye_, rx - 1, y - 2);

            lv_obj_clear_flag(mouth_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_radius(mouth_, 6, 0);
            lv_obj_set_size(mouth_, 10, 10);
            lv_obj_set_pos(mouth_, 59, y + 26);
            break;
        }
        case MochiMood::THINKING:
        case MochiMood::CONFUSED: {
            lv_obj_set_style_radius(left_eye_, 8, 0);
            lv_obj_set_style_radius(right_eye_, 6, 0);
            lv_obj_set_size(left_eye_, kEyeW, kEyeH);
            lv_obj_set_size(right_eye_, kEyeW, 16);
            lv_obj_set_pos(left_eye_, lx + 4, y - 2);
            lv_obj_set_pos(right_eye_, rx + 4, y + 6);

            lv_obj_clear_flag(accent_label_, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(accent_label_, "?");
            lv_obj_set_pos(accent_label_, 112, y);
            break;
        }
        case MochiMood::COOL: {
            lv_obj_set_style_radius(left_eye_, 3, 0);
            lv_obj_set_style_radius(right_eye_, 3, 0);
            lv_obj_set_size(left_eye_, 32, 14);
            lv_obj_set_size(right_eye_, 32, 14);
            lv_obj_set_pos(left_eye_, 22, y + 6);
            lv_obj_set_pos(right_eye_, 74, y + 6);

            lv_obj_clear_flag(mouth_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_radius(mouth_, 0, 0);
            lv_obj_set_size(mouth_, 20, 4);
            lv_obj_set_pos(mouth_, 54, y + 8);
            break;
        }
        case MochiMood::SLEEPY: {
            lv_obj_set_style_radius(left_eye_, 3, 0);
            lv_obj_set_style_radius(right_eye_, 3, 0);
            lv_obj_set_size(left_eye_, kEyeW, 6);
            lv_obj_set_size(right_eye_, kEyeW, 6);
            lv_obj_set_pos(left_eye_, lx, y + 14);
            lv_obj_set_pos(right_eye_, rx, y + 14);

            lv_obj_clear_flag(accent_label_, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(accent_label_, "zZ");
            lv_obj_set_pos(accent_label_, 104, y + bounce_y);
            break;
        }
        case MochiMood::EMBARRASSED: {
            lv_obj_set_style_radius(left_eye_, 7, 0);
            lv_obj_set_style_radius(right_eye_, 7, 0);
            lv_obj_set_size(left_eye_, 20, 20);
            lv_obj_set_size(right_eye_, 20, 20);
            lv_obj_set_pos(left_eye_, lx + 2, y + 2);
            lv_obj_set_pos(right_eye_, rx + 2, y + 2);

            lv_obj_clear_flag(accent_label_, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(accent_label_, "///     ///");
            lv_obj_set_pos(accent_label_, 24, y + 26);
            break;
        }
        case MochiMood::SILLY: {
            lv_obj_set_style_radius(left_eye_, 10, 0);
            lv_obj_set_style_radius(right_eye_, 4, 0);
            lv_obj_set_size(left_eye_, 24, 24);
            lv_obj_set_size(right_eye_, 20, 14);
            lv_obj_set_pos(left_eye_, lx, y);
            lv_obj_set_pos(right_eye_, rx + 2, y + 8);

            lv_obj_clear_flag(mouth_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_radius(mouth_, 4, 0);
            lv_obj_set_size(mouth_, 10, 9);
            lv_obj_set_pos(mouth_, 60, y + 26);
            break;
        }
    }
}

void MochiOledDisplay::AnimationTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<MochiOledDisplay*>(lv_timer_get_user_data(timer));
    if (self == nullptr) {
        return;
    }

    self->tick_count_++;

    // --- Mode 1: Flappy Bird (20 FPS) ---
    if (self->mode_ == MochiDisplayMode::FLAPPY_BIRD) {
        self->StepFlappyGame();
        return;
    }

    // --- Mode 2: 20-Minute Countdown (1 Hz decrement = every 20 ticks) ---
    if (self->mode_ == MochiDisplayMode::COUNTDOWN_20M) {
        if (!self->countdown_paused_ && self->countdown_remaining_sec_ > 0) {
            self->countdown_subtick_++;
            if (self->countdown_subtick_ >= 20) {
                self->countdown_subtick_ = 0;
                self->countdown_remaining_sec_--;
                self->UpdateCountdownUI();
            }
        }
        return;
    }

    // --- Mode 3: Mochi Face Animations ---
    int bounce_y = 0;
    bool can_blink = (self->current_mood_ == MochiMood::NEUTRAL ||
                      self->current_mood_ == MochiMood::LOVING ||
                      self->current_mood_ == MochiMood::EMBARRASSED ||
                      self->current_mood_ == MochiMood::THINKING);

    if (can_blink) {
        if (!self->is_blinking_ && self->tick_count_ >= self->next_blink_tick_) {
            self->is_blinking_ = true;
            self->next_blink_tick_ = self->tick_count_ + 3; // 150ms blink
        } else if (self->is_blinking_ && self->tick_count_ >= self->next_blink_tick_) {
            self->is_blinking_ = false;
            self->next_blink_tick_ = self->tick_count_ + 50 + (esp_random() % 55);
            if (self->current_mood_ == MochiMood::NEUTRAL) {
                int r = static_cast<int>(esp_random() % 3) - 1;
                self->look_offset_x_ = r * 5;
            }
        }
    } else {
        self->is_blinking_ = false;
    }

    if (self->current_mood_ == MochiMood::HAPPY ||
        self->current_mood_ == MochiMood::LAUGHING) {
        bounce_y = ((self->tick_count_ / 4) % 2 == 0) ? -2 : 2;
    } else if (self->current_mood_ == MochiMood::SLEEPY) {
        bounce_y = ((self->tick_count_ / 8) % 2 == 0) ? -2 : 1;
    }

    if (self->current_mood_ == MochiMood::CRYING && (self->tick_count_ % 2 == 0)) {
        self->tear_y_offset_ = (self->tear_y_offset_ + 2) % 10;
    }

    self->ApplyMoodGeometry(self->is_blinking_, self->look_offset_x_, bounce_y);
}
