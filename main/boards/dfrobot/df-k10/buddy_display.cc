#include "sdkconfig.h"
#if CONFIG_BUDDY_SCREEN

#include "buddy_display.h"

#include "application.h"
#include "assets/lang_config.h"
#include "lvgl_theme.h"

#include <esp_log.h>
#include <cstring>

#define TAG "BuddyDisplay"

extern "C" {
LV_FONT_DECLARE(buddy_text_18);
LV_FONT_DECLARE(buddy_small_14);
LV_FONT_DECLARE(buddy_title_28);
}

namespace {

// Glow, Night background (docs: BUDDY-design-decisions).
constexpr uint32_t kBackground = 0x0D131E;
constexpr uint32_t kCard = 0x151D2C;
constexpr uint32_t kInk = 0xFFFFFF;
constexpr uint32_t kMuted = 0x8F9BAD;
constexpr uint32_t kBody = 0xC6CEDA;
constexpr uint32_t kAccent = 0xF5C84B;  // Sun
constexpr uint32_t kEye = 0x1E1518;

constexpr int kBigFace = 104;
constexpr int kSmallFace = 40;
constexpr int kTopBar = 30;
constexpr int kBars = 5;

const char* kHint = "Press A to talk";

lv_obj_t* PlainBox(lv_obj_t* parent) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

bool StartsWith(const std::string& text, const std::string& prefix) {
    return !prefix.empty() && text.compare(0, prefix.size(), prefix) == 0;
}

}  // namespace

BuddyDisplay::BuddyDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
                           int width, int height, int offset_x, int offset_y, bool mirror_x,
                           bool mirror_y, bool swap_xy)
    : SpiLcdDisplay(panel_io, panel, width, height, offset_x, offset_y, mirror_x, mirror_y,
                    swap_xy) {}

void BuddyDisplay::SetupUI() {
    if (setup_ui_called_) {
        ESP_LOGW(TAG, "SetupUI() called multiple times, skipping duplicate call");
        return;
    }
    Display::SetupUI();
    DisplayLockGuard lock(this);
    auto theme = static_cast<LvglTheme*>(current_theme_);
    const lv_font_t* icon_font = theme != nullptr ? theme->icon_font()->font() : &buddy_small_14;

    lv_obj_t* screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(kBackground), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(screen, &buddy_text_18, 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(kInk), 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    container_ = PlainBox(screen);
    lv_obj_set_size(container_, LV_HOR_RES, LV_VER_RES);

    // Top bar: network icon, status (or clock), and the icons the base class updates.
    top_bar_ = PlainBox(screen);
    lv_obj_set_size(top_bar_, LV_HOR_RES, kTopBar);
    lv_obj_align(top_bar_, LV_ALIGN_TOP_MID, 0, 0);

    network_label_ = lv_label_create(top_bar_);
    lv_obj_set_style_text_font(network_label_, icon_font, 0);
    lv_obj_set_style_text_color(network_label_, lv_color_hex(kMuted), 0);
    lv_label_set_text(network_label_, "");
    lv_obj_align(network_label_, LV_ALIGN_LEFT_MID, 10, 0);

    lv_obj_t* right = PlainBox(top_bar_);
    lv_obj_set_size(right, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_ROW);
    lv_obj_align(right, LV_ALIGN_RIGHT_MID, -10, 0);
    mute_label_ = lv_label_create(right);
    battery_label_ = lv_label_create(right);
    for (lv_obj_t* label : {mute_label_, battery_label_}) {
        lv_obj_set_style_text_font(label, icon_font, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(kMuted), 0);
        lv_label_set_text(label, "");
    }

    status_bar_ = PlainBox(screen);
    lv_obj_set_size(status_bar_, LV_HOR_RES - 80, kTopBar);
    lv_obj_align(status_bar_, LV_ALIGN_TOP_MID, 0, 0);
    status_label_ = lv_label_create(status_bar_);
    notification_label_ = lv_label_create(status_bar_);
    for (lv_obj_t* label : {status_label_, notification_label_}) {
        lv_obj_set_width(label, LV_HOR_RES - 80);
        lv_obj_set_style_text_font(label, &buddy_small_14, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(kMuted), 0);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
    }
    lv_label_set_text(status_label_, Lang::Strings::INITIALIZING);
    lv_label_set_text(notification_label_, "");
    lv_obj_add_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);

    // Buddy's face: a sun-coloured circle with two eyes that blink.
    face_ = PlainBox(screen);
    lv_obj_set_style_bg_color(face_, lv_color_hex(kAccent), 0);
    lv_obj_set_style_bg_opa(face_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(face_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_color(face_, lv_color_hex(kAccent), 0);
    lv_obj_set_style_shadow_opa(face_, LV_OPA_40, 0);
    eyes_ = PlainBox(face_);
    lv_obj_set_size(eyes_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(eyes_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(eyes_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_center(eyes_);
    eye_left_ = PlainBox(eyes_);
    eye_right_ = PlainBox(eyes_);
    for (lv_obj_t* eye : {eye_left_, eye_right_}) {
        lv_obj_set_style_bg_color(eye, lv_color_hex(kEye), 0);
        lv_obj_set_style_bg_opa(eye, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(eye, LV_RADIUS_CIRCLE, 0);
    }
    emoji_box_ = face_;  // hidden by the base class while a picture is shown
    SetFaceGeometry(kBigFace, 150);

    lv_anim_t blink;
    lv_anim_init(&blink);
    lv_anim_set_var(&blink, this);
    lv_anim_set_exec_cb(&blink, BlinkAnimCb);
    lv_anim_set_values(&blink, 100, 10);
    lv_anim_set_duration(&blink, 90);
    lv_anim_set_reverse_duration(&blink, 110);
    lv_anim_set_repeat_delay(&blink, 3800);
    lv_anim_set_repeat_count(&blink, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&blink);

    // Gentle bob, so Buddy always looks alive.
    lv_anim_t bob;
    lv_anim_init(&bob);
    lv_anim_set_var(&bob, face_);
    lv_anim_set_exec_cb(&bob, [](void* obj, int32_t v) {
        lv_obj_set_style_translate_y(static_cast<lv_obj_t*>(obj), v, 0);
    });
    lv_anim_set_values(&bob, 0, -5);
    lv_anim_set_duration(&bob, 1100);
    lv_anim_set_reverse_duration(&bob, 1100);
    lv_anim_set_path_cb(&bob, lv_anim_path_ease_in_out);
    lv_anim_set_repeat_count(&bob, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&bob);

    hint_label_ = lv_label_create(screen);
    lv_obj_set_style_text_font(hint_label_, &buddy_text_18, 0);
    lv_obj_set_style_text_color(hint_label_, lv_color_hex(kBody), 0);
    lv_label_set_text(hint_label_, kHint);
    lv_obj_align(hint_label_, LV_ALIGN_TOP_MID, 0, 232);

    // Sound wave under the face while Buddy listens.
    wave_ = PlainBox(screen);
    lv_obj_set_size(wave_, kBars * 14, 34);
    lv_obj_set_flex_flow(wave_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wave_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_align(wave_, LV_ALIGN_TOP_MID, 0, 226);
    for (int i = 0; i < kBars; i++) {
        lv_obj_t* bar = PlainBox(wave_);
        lv_obj_set_size(bar, 7, 12);
        lv_obj_set_style_radius(bar, 4, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(kAccent), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, bar);
        lv_anim_set_exec_cb(&a, BarAnimCb);
        lv_anim_set_values(&a, 10, 34);
        lv_anim_set_duration(&a, 420 + i * 60);
        lv_anim_set_reverse_duration(&a, 420 + i * 60);
        lv_anim_set_delay(&a, i * 120);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&a);
    }

    // The words: the learner's question, then the answer, wrapped. New lines
    // push older ones upwards; the text never restarts from the beginning.
    text_box_ = lv_obj_create(screen);
    lv_obj_remove_style_all(text_box_);
    lv_obj_set_size(text_box_, LV_HOR_RES, LV_VER_RES - 82);
    lv_obj_align(text_box_, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_pad_hor(text_box_, 18, 0);
    lv_obj_set_style_pad_bottom(text_box_, 16, 0);
    lv_obj_set_style_pad_row(text_box_, 8, 0);
    lv_obj_set_flex_flow(text_box_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(text_box_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(text_box_, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(text_box_, LV_OBJ_FLAG_CLICKABLE);

    question_label_ = lv_label_create(text_box_);
    lv_obj_set_width(question_label_, lv_pct(100));
    lv_obj_set_style_text_font(question_label_, &buddy_small_14, 0);
    lv_obj_set_style_text_color(question_label_, lv_color_hex(kMuted), 0);
    lv_label_set_long_mode(question_label_, LV_LABEL_LONG_WRAP);

    answer_label_ = lv_label_create(text_box_);
    lv_obj_set_width(answer_label_, lv_pct(100));
    lv_obj_set_style_text_font(answer_label_, &buddy_text_18, 0);
    lv_obj_set_style_text_color(answer_label_, lv_color_hex(kInk), 0);
    lv_obj_set_style_text_line_space(answer_label_, 4, 0);
    lv_label_set_long_mode(answer_label_, LV_LABEL_LONG_WRAP);
    chat_message_label_ = answer_label_;

    // A picture sent by the server shows here for a few seconds.
    preview_image_ = lv_image_create(screen);
    lv_obj_set_size(preview_image_, width_ / 2, height_ / 2);
    lv_obj_align(preview_image_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(preview_image_, LV_OBJ_FLAG_HIDDEN);

    low_battery_popup_ = PlainBox(screen);
    lv_obj_set_size(low_battery_popup_, LV_HOR_RES - 24, 44);
    lv_obj_align(low_battery_popup_, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_set_style_bg_color(low_battery_popup_, lv_color_hex(kCard), 0);
    lv_obj_set_style_bg_opa(low_battery_popup_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(low_battery_popup_, 14, 0);
    low_battery_label_ = lv_label_create(low_battery_popup_);
    lv_obj_set_style_text_font(low_battery_label_, &buddy_small_14, 0);
    lv_label_set_text(low_battery_label_, Lang::Strings::BATTERY_NEED_CHARGE);
    lv_obj_center(low_battery_label_);
    lv_obj_add_flag(low_battery_popup_, LV_OBJ_FLAG_HIDDEN);

    UpdateLayout();
}

void BuddyDisplay::SetFaceGeometry(int size, int center_y) {
    face_size_ = size;
    eye_height_ = size * 17 / 100;
    lv_obj_set_size(face_, size, size);
    lv_obj_set_style_shadow_width(face_, size / 3, 0);
    lv_obj_align(face_, LV_ALIGN_TOP_MID, 0, center_y - size / 2);
    lv_obj_set_style_pad_column(eyes_, size * 16 / 100, 0);
    int eye_width = size * 10 / 100;
    lv_obj_set_size(eye_left_, eye_width, eye_height_);
    lv_obj_set_size(eye_right_, eye_width, eye_height_);
    lv_obj_center(eyes_);
}

void BuddyDisplay::FaceAnimCb(void* var, int32_t value) {
    // value runs 0 (big, centred) .. 1000 (small, at the top), with a little overshoot.
    auto self = static_cast<BuddyDisplay*>(var);
    int size = kBigFace + (kSmallFace - kBigFace) * value / 1000;
    int center_y = 150 + (56 - 150) * value / 1000;
    self->SetFaceGeometry(size, center_y);
}

void BuddyDisplay::BlinkAnimCb(void* var, int32_t value) {
    auto self = static_cast<BuddyDisplay*>(var);
    int h = self->eye_height_ * value / 100;
    if (h < 2) {
        h = 2;
    }
    lv_obj_set_height(self->eye_left_, h);
    lv_obj_set_height(self->eye_right_, h);
}

void BuddyDisplay::BarAnimCb(void* var, int32_t value) {
    lv_obj_set_height(static_cast<lv_obj_t*>(var), value);
}

void BuddyDisplay::MoveFace(bool small) {
    if (face_ == nullptr || small == face_small_) {
        return;
    }
    face_small_ = small;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, this);
    lv_anim_set_exec_cb(&a, FaceAnimCb);
    lv_anim_set_values(&a, small ? 0 : 1000, small ? 1000 : 0);
    lv_anim_set_duration(&a, 380);
    lv_anim_set_path_cb(&a, lv_anim_path_overshoot);
    lv_anim_start(&a);
}

void BuddyDisplay::UpdateLayout() {
    if (face_ == nullptr) {
        return;
    }
    DeviceState state = Application::GetInstance().GetDeviceState();
    bool listening = state == kDeviceStateListening;
    bool idle = state == kDeviceStateIdle || state == kDeviceStateUnknown;
    bool has_text = !answer_.empty() || !question_.empty();
    // While listening the screen shows only Buddy's face and the sound wave.
    bool show_text = has_text && !listening && !idle;

    MoveFace(show_text);
    if (show_text) {
        lv_obj_remove_flag(text_box_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(text_box_, LV_OBJ_FLAG_HIDDEN);
    }
    if (listening) {
        lv_obj_remove_flag(wave_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(wave_, LV_OBJ_FLAG_HIDDEN);
    }
    if (idle) {
        lv_obj_remove_flag(hint_label_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(hint_label_, LV_OBJ_FLAG_HIDDEN);
    }
}

void BuddyDisplay::ShowText() {
    lv_label_set_text(question_label_, question_.c_str());
    if (question_.empty()) {
        lv_obj_add_flag(question_label_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(question_label_, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(answer_label_, answer_.c_str());
    // Move up just enough to show the newest line, smoothly.
    lv_obj_update_layout(text_box_);
    int32_t below = lv_obj_get_scroll_bottom(text_box_);
    if (below > 0) {
        lv_obj_scroll_by_bounded(text_box_, 0, -below, LV_ANIM_ON);
    }
}

void BuddyDisplay::SetStatus(const char* status) {
    LvglDisplay::SetStatus(status);
    DisplayLockGuard lock(this);
    UpdateLayout();
}

bool BuddyDisplay::SetEmotion(const char* emotion) {
    // Buddy has one face; emotions from the server don't swap it for emoji.
    (void)emotion;
    return true;
}

void BuddyDisplay::SetChatMessage(const char* role, const char* content) {
    if (answer_label_ == nullptr) {
        return;
    }
    DisplayLockGuard lock(this);
    std::string text = content != nullptr ? content : "";
    bool reset_scroll = false;
    if (role != nullptr && strcmp(role, "user") == 0) {
        question_ = text;
        answer_.clear();
        reset_scroll = true;
    } else if (role != nullptr && strcmp(role, "assistant") == 0) {
        // The server resends the answer so far with each new sentence: keep
        // the text in place and add to it, rather than starting again.
        if (!StartsWith(text, answer_)) {
            reset_scroll = true;
        }
        answer_ = text;
    } else {
        // System messages (Wi-Fi setup, errors) replace the screen's words.
        question_.clear();
        answer_ = text;
        reset_scroll = true;
    }
    if (reset_scroll) {
        lv_obj_scroll_to_y(text_box_, 0, LV_ANIM_OFF);
    }
    ShowText();
    UpdateLayout();
}

void BuddyDisplay::RemoveChatMessage(const char* role, const char* content) {
    DisplayLockGuard lock(this);
    if (content != nullptr && answer_ == content) {
        answer_.clear();
        ShowText();
        UpdateLayout();
    }
}

void BuddyDisplay::ClearChatMessages() {
    if (answer_label_ == nullptr) {
        return;
    }
    DisplayLockGuard lock(this);
    question_.clear();
    answer_.clear();
    lv_obj_scroll_to_y(text_box_, 0, LV_ANIM_OFF);
    ShowText();
    UpdateLayout();
}

void BuddyDisplay::SetTheme(Theme* theme) {
    // The Buddy screen keeps its own colours; just remember the theme.
    Display::SetTheme(theme);
}

void BuddyDisplay::SetHideSubtitle(bool hide) { hide_subtitle_ = hide; }

#endif  // CONFIG_BUDDY_SCREEN
