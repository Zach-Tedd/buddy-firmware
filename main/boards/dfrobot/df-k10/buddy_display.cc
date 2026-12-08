#include "sdkconfig.h"
#if CONFIG_BUDDY_SCREEN

#include "buddy_display.h"

#include "application.h"
#include "assets/lang_config.h"
#include "lvgl_theme.h"

#include <cJSON.h>
#include <esp_log.h>
#include <cstring>

#define TAG "BuddyDisplay"

extern "C" {
LV_FONT_DECLARE(buddy_text_18);
LV_FONT_DECLARE(buddy_small_14);
LV_FONT_DECLARE(buddy_title_28);
}

namespace {

// Glow, Night background (BUDDY-design-decisions).
constexpr uint32_t kBackground = 0x0D131E;
constexpr uint32_t kCard = 0x151D2C;
constexpr uint32_t kLine = 0x2A3446;
constexpr uint32_t kInk = 0xFFFFFF;
constexpr uint32_t kMuted = 0x8F9BAD;
constexpr uint32_t kBody = 0xC6CEDA;
constexpr uint32_t kAccent = 0xF5C84B;  // Sun
constexpr uint32_t kScience = 0x5ED3B0;
constexpr uint32_t kGlass = 0xC9D3E0;
constexpr uint32_t kEye = 0x1E1518;

constexpr int kLeft = 20;          // left margin of the content
constexpr int kWidth = 200;        // content width
constexpr int kBars = 5;
constexpr size_t kTitleMaxChars = 26;  // longer key ideas use the body font

const char* const kExamples[] = {
    "\"What is a mixture?\"",
    "\"How do I add 1/2 and 1/4?\"",
    "\"Why does ice float?\"",
    "\"Ngeli ya A-WA ni nini?\"",
};

lv_obj_t* PlainBox(lv_obj_t* parent) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

lv_obj_t* Label(lv_obj_t* parent, const lv_font_t* font, uint32_t color, int width) {
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    if (width > 0) {
        lv_obj_set_width(label, width);
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    }
    lv_label_set_text(label, "");
    return label;
}

void Show(lv_obj_t* obj, bool visible) {
    if (obj == nullptr) {
        return;
    }
    if (visible) {
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

void Loop(lv_obj_t* obj, lv_anim_exec_xcb_t cb, int32_t from, int32_t to, uint32_t ms,
          uint32_t delay = 0) {
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, cb);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_reverse_duration(&a, ms);
    lv_anim_set_delay(&a, delay);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
}

void SetHeight(void* obj, int32_t v) { lv_obj_set_height(static_cast<lv_obj_t*>(obj), v); }
void SetOpa(void* obj, int32_t v) {
    lv_obj_set_style_opa(static_cast<lv_obj_t*>(obj), static_cast<lv_opa_t>(v), 0);
}
void SetTranslateX(void* obj, int32_t v) {
    lv_obj_set_style_translate_x(static_cast<lv_obj_t*>(obj), v, 0);
}
void SetTranslateY(void* obj, int32_t v) {
    lv_obj_set_style_translate_y(static_cast<lv_obj_t*>(obj), v, 0);
}

void FadeIn(lv_obj_t* obj) {
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, SetOpa);
    lv_anim_set_values(&a, 0, 255);
    lv_anim_set_duration(&a, 350);
    lv_anim_start(&a);
}

// The first sentence of `text`, or all of it.
std::string FirstSentence(const std::string& text) {
    for (size_t i = 0; i + 1 < text.size(); i++) {
        char c = text[i];
        if ((c == '.' || c == '?' || c == '!') && text[i + 1] == ' ') {
            return text.substr(0, i + 1);
        }
    }
    return text;
}

std::string JsonString(const cJSON* obj, const char* key) {
    const cJSON* item = cJSON_GetObjectItem(obj, key);
    return cJSON_IsString(item) ? item->valuestring : "";
}

}  // namespace

BuddyDisplay::BuddyDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel,
                           int width, int height, int offset_x, int offset_y, bool mirror_x,
                           bool mirror_y, bool swap_xy)
    : SpiLcdDisplay(panel_io, panel, width, height, offset_x, offset_y, mirror_x, mirror_y,
                    swap_xy) {}

BuddyDisplay::~BuddyDisplay() {
    if (try_timer_ != nullptr) {
        lv_timer_delete(try_timer_);
    }
}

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

    // Top-left: network icon and who/what (or the device's status).
    top_bar_ = PlainBox(screen);
    lv_obj_set_size(top_bar_, 150, 26);
    lv_obj_set_pos(top_bar_, 8, 8);
    network_label_ = Label(top_bar_, icon_font, kMuted, 0);
    lv_obj_align(network_label_, LV_ALIGN_LEFT_MID, 0, 0);
    head_label_ = Label(top_bar_, &buddy_small_14, kMuted, 0);
    lv_obj_set_width(head_label_, 124);
    lv_label_set_long_mode(head_label_, LV_LABEL_LONG_DOT);
    lv_obj_align(head_label_, LV_ALIGN_LEFT_MID, 24, 0);

    // The base class writes status and notifications here; status is shown
    // through head_label_, notifications (e.g. volume) over it.
    status_bar_ = PlainBox(screen);
    lv_obj_set_size(status_bar_, 150, 26);
    lv_obj_set_pos(status_bar_, 32, 8);
    status_label_ = Label(status_bar_, &buddy_small_14, kMuted, 0);
    Show(status_label_, false);
    notification_label_ = Label(status_bar_, &buddy_small_14, kAccent, 0);
    lv_obj_set_style_bg_color(notification_label_, lv_color_hex(kBackground), 0);
    lv_obj_set_style_bg_opa(notification_label_, LV_OPA_COVER, 0);
    lv_obj_align(notification_label_, LV_ALIGN_LEFT_MID, 0, 0);
    Show(notification_label_, false);
    mute_label_ = Label(status_bar_, icon_font, kMuted, 0);
    battery_label_ = Label(status_bar_, icon_font, kMuted, 0);
    Show(mute_label_, false);
    Show(battery_label_, false);

    // Top-right edge, next to the K10's side buttons: what button A does now.
    tab_a_ = PlainBox(screen);
    lv_obj_set_size(tab_a_, LV_SIZE_CONTENT, 28);
    lv_obj_set_style_bg_color(tab_a_, lv_color_hex(kCard), 0);
    lv_obj_set_style_bg_opa(tab_a_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(tab_a_, 14, 0);
    lv_obj_set_style_pad_left(tab_a_, 12, 0);
    lv_obj_set_style_pad_right(tab_a_, 18, 0);  // runs off the edge
    lv_obj_set_flex_flow(tab_a_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tab_a_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(tab_a_, 8, 0);
    lv_obj_align(tab_a_, LV_ALIGN_TOP_RIGHT, 14, 8);
    tab_a_label_ = Label(tab_a_, &buddy_small_14, kInk, 0);
    lv_obj_t* key = PlainBox(tab_a_);
    lv_obj_set_size(key, 22, 22);
    lv_obj_set_style_radius(key, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(key, lv_color_hex(kAccent), 0);
    lv_obj_set_style_bg_opa(key, LV_OPA_COVER, 0);
    lv_obj_t* key_label = Label(key, &buddy_small_14, kEye, 0);
    lv_label_set_text(key_label, "A");
    lv_obj_center(key_label);

    // Buddy's face: sun-coloured, blinks and gently bobs.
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
    eye_left_ = PlainBox(eyes_);
    eye_right_ = PlainBox(eyes_);
    for (lv_obj_t* eye : {eye_left_, eye_right_}) {
        lv_obj_set_style_bg_color(eye, lv_color_hex(kEye), 0);
        lv_obj_set_style_bg_opa(eye, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(eye, LV_RADIUS_CIRCLE, 0);
    }
    emoji_box_ = face_;  // hidden by the base class while a picture is shown
    PlaceFace(56, kLeft, 48);
    Loop(face_, SetTranslateY, 0, -5, 1100);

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

    // Sound wave while listening.
    wave_ = PlainBox(screen);
    lv_obj_set_size(wave_, kBars * 14, 34);
    lv_obj_set_flex_flow(wave_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wave_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < kBars; i++) {
        lv_obj_t* bar = PlainBox(wave_);
        lv_obj_set_size(bar, 7, 12);
        lv_obj_set_style_radius(bar, 4, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(kAccent), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        Loop(bar, SetHeight, 10, 34, 420 + i * 60, i * 120);
    }

    // Welcome
    welcome_title_ = Label(screen, &buddy_title_28, kInk, kWidth);
    lv_obj_set_pos(welcome_title_, kLeft, 116);
    welcome_body_ = Label(screen, &buddy_text_18, kBody, kWidth);
    lv_obj_set_style_text_line_space(welcome_body_, 3, 0);
    lv_obj_set_pos(welcome_body_, kLeft, 154);
    try_card_ = PlainBox(screen);
    lv_obj_set_size(try_card_, kWidth, 64);
    lv_obj_set_pos(try_card_, kLeft, 240);
    lv_obj_set_style_bg_color(try_card_, lv_color_hex(kCard), 0);
    lv_obj_set_style_bg_opa(try_card_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(try_card_, 14, 0);
    lv_obj_set_style_pad_all(try_card_, 10, 0);
    lv_obj_t* try_small = Label(try_card_, &buddy_small_14, kMuted, 0);
    lv_label_set_text(try_small, "Try asking");
    try_label_ = Label(try_card_, &buddy_text_18, kInk, kWidth - 20);
    lv_label_set_long_mode(try_label_, LV_LABEL_LONG_DOT);
    lv_obj_set_height(try_label_, 24);
    lv_obj_set_pos(try_label_, 0, 20);
    lv_label_set_text(try_label_, kExamples[0]);
    try_timer_ = lv_timer_create(TryTimerCb, 4000, this);

    // Listening and Asked
    prompt_label_ = Label(screen, &buddy_text_18, kBody, kWidth);
    lv_obj_set_style_text_align(prompt_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(prompt_label_, kLeft, 250);
    asked_small_ = Label(screen, &buddy_small_14, kMuted, 0);
    lv_label_set_text(asked_small_, "You asked");
    lv_obj_set_pos(asked_small_, kLeft, 56);
    question_label_ = Label(screen, &buddy_text_18, kInk, kWidth);
    lv_obj_set_style_text_line_space(question_label_, 3, 0);
    lv_obj_set_pos(question_label_, kLeft, 80);
    thinking_ = PlainBox(screen);
    lv_obj_set_size(thinking_, LV_SIZE_CONTENT, 34);
    lv_obj_set_pos(thinking_, kLeft + 46, 252);
    lv_obj_set_flex_flow(thinking_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(thinking_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(thinking_, 6, 0);
    for (int i = 0; i < 3; i++) {
        lv_obj_t* dot = PlainBox(thinking_);
        lv_obj_set_size(dot, 9, 9);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(kAccent), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        Loop(dot, SetOpa, 60, 255, 500, i * 180);
    }
    lv_obj_t* thinking_text = Label(thinking_, &buddy_text_18, kBody, 0);
    lv_obj_set_style_pad_left(thinking_text, 6, 0);
    lv_label_set_text(thinking_text, "Thinking...");

    // Answer and Next
    chip_label_ = Label(screen, &buddy_small_14, kScience, 0);
    lv_obj_set_style_bg_color(chip_label_, lv_color_hex(kCard), 0);
    lv_obj_set_style_bg_opa(chip_label_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(chip_label_, 10, 0);
    lv_obj_set_style_pad_hor(chip_label_, 8, 0);
    lv_obj_set_style_pad_ver(chip_label_, 3, 0);
    lv_obj_set_pos(chip_label_, kLeft, 44);
    stage_ = PlainBox(screen);
    lv_obj_set_size(stage_, kWidth, 112);
    lv_obj_set_pos(stage_, kLeft, 74);
    lv_obj_set_style_bg_color(stage_, lv_color_hex(kCard), 0);
    lv_obj_set_style_bg_opa(stage_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(stage_, 16, 0);
    key_title_ = Label(screen, &buddy_title_28, kInk, kWidth);
    key_body_ = Label(screen, &buddy_text_18, kInk, kWidth);
    caption_label_ = Label(screen, &buddy_text_18, kBody, kWidth);
    lv_obj_set_style_text_line_space(caption_label_, 3, 0);
    lv_label_set_long_mode(caption_label_, LV_LABEL_LONG_DOT);

    system_label_ = Label(screen, &buddy_text_18, kBody, kWidth);
    lv_obj_set_style_text_line_space(system_label_, 3, 0);
    lv_obj_set_pos(system_label_, kLeft, 120);

    // A picture sent by the server shows here for a few seconds.
    preview_image_ = lv_image_create(screen);
    lv_obj_set_size(preview_image_, width_ / 2, height_ / 2);
    lv_obj_align(preview_image_, LV_ALIGN_CENTER, 0, 0);
    Show(preview_image_, false);

    low_battery_popup_ = PlainBox(screen);
    lv_obj_set_size(low_battery_popup_, LV_HOR_RES - 24, 44);
    lv_obj_align(low_battery_popup_, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_set_style_bg_color(low_battery_popup_, lv_color_hex(kCard), 0);
    lv_obj_set_style_bg_opa(low_battery_popup_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(low_battery_popup_, 14, 0);
    low_battery_label_ = Label(low_battery_popup_, &buddy_small_14, kInk, 0);
    lv_label_set_text(low_battery_label_, Lang::Strings::BATTERY_NEED_CHARGE);
    lv_obj_center(low_battery_label_);
    Show(low_battery_popup_, false);

    chat_message_label_ = caption_label_;
    UpdateLayout();
}

void BuddyDisplay::PlaceFace(int size, int x, int y) {
    face_size_ = size;
    eye_height_ = size * 17 / 100;
    lv_obj_set_size(face_, size, size);
    lv_obj_set_pos(face_, x, y);
    lv_obj_set_style_shadow_width(face_, size / 3, 0);
    lv_obj_set_style_pad_column(eyes_, size * 16 / 100, 0);
    int eye_width = size * 10 / 100 + 1;
    lv_obj_set_size(eye_left_, eye_width, eye_height_);
    lv_obj_set_size(eye_right_, eye_width, eye_height_);
    lv_obj_center(eyes_);
}

void BuddyDisplay::BlinkAnimCb(void* var, int32_t value) {
    auto self = static_cast<BuddyDisplay*>(var);
    int h = self->eye_height_ * value / 100;
    lv_obj_set_height(self->eye_left_, h < 2 ? 2 : h);
    lv_obj_set_height(self->eye_right_, h < 2 ? 2 : h);
}

void BuddyDisplay::TryTimerCb(lv_timer_t* timer) {
    auto self = static_cast<BuddyDisplay*>(lv_timer_get_user_data(timer));
    if (self->mode_ != Mode::kWelcome) {
        return;
    }
    self->try_index_ = (self->try_index_ + 1) % (sizeof(kExamples) / sizeof(kExamples[0]));
    lv_label_set_text(self->try_label_, kExamples[self->try_index_]);
    FadeIn(self->try_label_);
}

void BuddyDisplay::SetTab(const char* text) {
    if (text == nullptr) {
        Show(tab_a_, false);
        return;
    }
    lv_label_set_text(tab_a_label_, text);
    Show(tab_a_, true);
}

std::string BuddyDisplay::SubjectTitle() const {
    if (subject_ == "maths") return "Maths";
    if (subject_ == "science") return "Science";
    if (subject_ == "kiswahili") return "Kiswahili";
    if (subject_ == "english") return "English";
    if (subject_ == "ai_literacy") return "About AI";
    return "";
}

void BuddyDisplay::ShowKeyIdea(int y) {
    std::string idea = key_idea_.empty() ? FirstSentence(answer_) : key_idea_;
    bool big = idea.size() <= kTitleMaxChars;
    lv_label_set_text(key_title_, big ? idea.c_str() : "");
    lv_label_set_text(key_body_, big ? "" : idea.c_str());
    lv_obj_set_pos(key_title_, kLeft, y);
    lv_obj_set_pos(key_body_, kLeft, y);
    Show(key_title_, big && !idea.empty());
    Show(key_body_, !big && !idea.empty());
    lv_obj_update_layout(big ? key_title_ : key_body_);
}

// ---------------------------------------------------------------- animations

void BuddyDisplay::BuildStage() {
    lv_obj_clean(stage_);
    if (animation_ == "mixture") {
        BuildMixture();
    } else if (animation_ == "fraction_parts") {
        BuildFractionParts();
    }
}

void BuddyDisplay::BuildMixture() {
    // A beaker of water with grains of sand drifting in it, never joining.
    lv_obj_t* beaker = PlainBox(stage_);
    lv_obj_set_size(beaker, 84, 90);
    lv_obj_align(beaker, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_border_color(beaker, lv_color_hex(kGlass), 0);
    lv_obj_set_style_border_width(beaker, 3, 0);
    lv_obj_set_style_border_side(
        beaker, static_cast<lv_border_side_t>(LV_BORDER_SIDE_LEFT | LV_BORDER_SIDE_RIGHT |
                                              LV_BORDER_SIDE_BOTTOM), 0);
    lv_obj_set_style_radius(beaker, 14, 0);
    lv_obj_set_style_clip_corner(beaker, true, 0);
    lv_obj_t* water = PlainBox(beaker);
    lv_obj_set_size(water, lv_pct(100), 60);
    lv_obj_align(water, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(water, lv_color_hex(kScience), 0);
    lv_obj_set_style_bg_opa(water, LV_OPA_20, 0);
    const int grains[][3] = {{14, 58, 0}, {40, 38, 1}, {60, 62, 0}, {26, 26, 1}, {52, 18, 0}};
    for (const auto& g : grains) {
        lv_obj_t* grain = PlainBox(beaker);
        int size = g[2] ? 7 : 10;
        lv_obj_set_size(grain, size, size);
        lv_obj_set_pos(grain, g[0], g[1]);
        lv_obj_set_style_radius(grain, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(grain, lv_color_hex(g[2] ? 0x2FB892 : kAccent), 0);
        lv_obj_set_style_bg_opa(grain, LV_OPA_COVER, 0);
        Loop(grain, SetTranslateX, 0, g[2] ? -12 : 10, 1500 + g[0] * 10);
        Loop(grain, SetTranslateY, 0, g[2] ? 8 : -14, 1300 + g[1] * 10);
    }
}

void BuddyDisplay::BuildFractionParts() {
    // A circle cut into four equal parts; three light up, one by one: 3/4.
    for (int i = 0; i < 4; i++) {
        lv_obj_t* arc = lv_arc_create(stage_);
        lv_obj_set_size(arc, 92, 92);
        lv_obj_align(arc, LV_ALIGN_CENTER, 0, 0);
        lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
        lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
        lv_arc_set_bg_angles(arc, 0, 0);
        lv_arc_set_angles(arc, 270 + i * 90 + 3, 270 + (i + 1) * 90 - 3);
        lv_obj_set_style_arc_width(arc, 24, LV_PART_INDICATOR);
        lv_obj_set_style_arc_rounded(arc, false, LV_PART_INDICATOR);
        lv_obj_set_style_arc_opa(arc, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_arc_color(arc, lv_color_hex(i < 3 ? kAccent : kLine), LV_PART_INDICATOR);
        if (i < 3) {
            Loop(arc, SetOpa, 70, 255, 700, i * 450);
        }
    }
}

// ---------------------------------------------------------------- layout

void BuddyDisplay::SetCaption(const std::string& sentence) {
    lv_label_set_text(caption_label_, sentence.c_str());
    FadeIn(caption_label_);
}

void BuddyDisplay::ShowMode(Mode mode) {
    bool changed = mode != mode_;
    mode_ = mode;
    bool welcome = mode == Mode::kWelcome;
    bool listening = mode == Mode::kListening;
    bool asked = mode == Mode::kAsked;
    bool answer = mode == Mode::kAnswer;
    bool next = mode == Mode::kNext;
    bool system = mode == Mode::kSystem;

    Show(welcome_title_, welcome);
    Show(welcome_body_, welcome);
    Show(try_card_, welcome);
    Show(prompt_label_, listening || next);
    Show(asked_small_, asked);
    Show(question_label_, asked);
    Show(thinking_, asked);
    Show(chip_label_, answer || next);
    Show(caption_label_, answer);
    Show(system_label_, system);
    Show(wave_, listening || next);
    bool has_stage = answer && !animation_.empty();
    Show(stage_, has_stage);
    if (!answer && !next) {
        Show(key_title_, false);
        Show(key_body_, false);
    }

    std::string head = learner_name_.empty() ? "Buddy" : learner_name_;
    if (!subject_.empty()) {
        head += "  \xC2\xB7  " + SubjectTitle();
    }

    switch (mode) {
        case Mode::kWelcome: {
            PlaceFace(56, kLeft, 48);
            std::string hello = learner_name_.empty() ? "Hi! I'm Buddy." : "Hi, " + learner_name_ + "!";
            lv_label_set_text(welcome_title_, hello.c_str());
            lv_label_set_text(welcome_body_,
                              "I help with Grade 7 Maths, Science and Kiswahili. Ask me anything.");
            SetTab("Talk");
            break;
        }
        case Mode::kListening:
            PlaceFace(96, (LV_HOR_RES - 96) / 2, 84);
            lv_obj_align(wave_, LV_ALIGN_TOP_MID, 0, 200);
            lv_obj_set_pos(prompt_label_, kLeft, 248);
            lv_label_set_text(prompt_label_, "I'm listening.\nAsk your question.");
            SetTab("Stop");
            break;
        case Mode::kAsked:
            PlaceFace(34, kLeft, 252);
            lv_label_set_text(question_label_, ("\"" + question_ + "\"").c_str());
            SetTab("Stop");
            break;
        case Mode::kAnswer: {
            std::string chip = topic_title_.empty() ? SubjectTitle() : topic_title_;
            lv_label_set_text(chip_label_, chip.c_str());
            Show(chip_label_, !chip.empty());
            int y;
            if (has_stage) {
                Show(face_, false);
                y = 196;
            } else {
                PlaceFace(44, kLeft, 76);
                Show(face_, true);
                y = 132;
            }
            ShowKeyIdea(y);
            lv_obj_t* key = lv_obj_has_flag(key_title_, LV_OBJ_FLAG_HIDDEN) ? key_body_ : key_title_;
            int caption_y = y + lv_obj_get_height(key) + 10;
            lv_obj_set_pos(caption_label_, kLeft, caption_y);
            lv_obj_set_height(caption_label_, LV_VER_RES - caption_y - 6);
            SetTab("Stop");
            break;
        }
        case Mode::kNext: {
            std::string chip = topic_title_.empty() ? SubjectTitle() : topic_title_;
            lv_label_set_text(chip_label_, chip.c_str());
            Show(chip_label_, !chip.empty());
            PlaceFace(34, kLeft, 264);
            ShowKeyIdea(84);
            lv_obj_t* key = lv_obj_has_flag(key_title_, LV_OBJ_FLAG_HIDDEN) ? key_body_ : key_title_;
            int y = 84 + lv_obj_get_height(key) + 14;
            lv_obj_set_pos(prompt_label_, kLeft, y);
            lv_label_set_text(prompt_label_, "Ask more - I'm listening.");
            lv_obj_set_style_text_align(prompt_label_, LV_TEXT_ALIGN_LEFT, 0);
            lv_obj_align(wave_, LV_ALIGN_TOP_LEFT, kLeft + 46, 264);
            SetTab("Done");
            break;
        }
        case Mode::kSystem:
            PlaceFace(56, kLeft, 48);
            lv_label_set_text(system_label_, system_text_.c_str());
            // After an error Buddy is idle again: A starts a new conversation.
            SetTab(Application::GetInstance().GetDeviceState() == kDeviceStateIdle ? "Talk" : nullptr);
            break;
    }
    if (mode != Mode::kNext) {
        lv_obj_set_style_text_align(prompt_label_, LV_TEXT_ALIGN_CENTER, 0);
    }
    if (mode != Mode::kAnswer || animation_.empty()) {
        Show(face_, true);
    }
    lv_label_set_text(head_label_, head.c_str());
    if (changed && (answer || next || asked)) {
        FadeIn(answer ? caption_label_ : (asked ? question_label_ : prompt_label_));
    }
}

void BuddyDisplay::UpdateLayout() {
    if (face_ == nullptr) {
        return;
    }
    DeviceState state = Application::GetInstance().GetDeviceState();
    Mode mode;
    switch (state) {
        case kDeviceStateIdle:
            // The conversation is over: start the next one fresh.
            question_.clear();
            answer_.clear();
            topic_title_.clear();
            key_idea_.clear();
            animation_.clear();
            answered_ = false;
            if (system_from_status_) {
                system_text_.clear();
                system_from_status_ = false;
            }
            mode = system_text_.empty() ? Mode::kWelcome : Mode::kSystem;
            break;
        case kDeviceStateConnecting:
            system_text_.clear();
            mode = Mode::kWelcome;
            break;
        case kDeviceStateListening:
            if (answered_) {
                mode = Mode::kNext;
            } else if (!question_.empty()) {
                mode = Mode::kAsked;
            } else {
                mode = Mode::kListening;
            }
            break;
        case kDeviceStateSpeaking:
            answered_ = true;
            mode = Mode::kAnswer;
            break;
        default:
            // Starting, Wi-Fi setup, activation, upgrades, errors.
            if (system_text_.empty()) {
                system_text_ = lv_label_get_text(status_label_);
                system_from_status_ = true;
            }
            mode = Mode::kSystem;
            break;
    }
    if (state == kDeviceStateListening || state == kDeviceStateSpeaking) {
        system_text_.clear();
    }
    ShowMode(mode);
    if (state == kDeviceStateConnecting) {
        lv_label_set_text(head_label_, Lang::Strings::CONNECTING);
    }
}

// ---------------------------------------------------------------- inputs

void BuddyDisplay::SetStatus(const char* status) {
    LvglDisplay::SetStatus(status);
    DisplayLockGuard lock(this);
    DeviceState state = Application::GetInstance().GetDeviceState();
    bool conversation = state == kDeviceStateIdle || state == kDeviceStateConnecting ||
                        state == kDeviceStateListening || state == kDeviceStateSpeaking;
    if (!conversation && status != nullptr && (system_text_.empty() || system_from_status_)) {
        system_text_ = status;
        system_from_status_ = true;
    }
    UpdateLayout();
}

bool BuddyDisplay::SetEmotion(const char* emotion) {
    // Buddy has one face; emotions from the server don't swap it for emoji.
    (void)emotion;
    return true;
}

void BuddyDisplay::SetChatMessage(const char* role, const char* content) {
    if (face_ == nullptr) {
        return;
    }
    DisplayLockGuard lock(this);
    std::string text = content != nullptr ? content : "";
    if (role != nullptr && strcmp(role, "user") == 0) {
        // A new question: forget the last answer.
        question_ = text;
        answer_.clear();
        topic_title_.clear();
        key_idea_.clear();
        animation_.clear();
        answered_ = false;
        lv_label_set_text(caption_label_, "");
    } else if (role != nullptr && strcmp(role, "assistant") == 0) {
        // The server resends everything said so far with each sentence: show
        // only the newest sentence as the caption.
        std::string sentence = text;
        if (!answer_.empty() && text.compare(0, answer_.size(), answer_) == 0) {
            sentence = text.substr(answer_.size());
            size_t start = sentence.find_first_not_of(' ');
            sentence = start == std::string::npos ? "" : sentence.substr(start);
        }
        answer_ = text;
        // The first sentence is the key idea, already shown large.
        std::string idea = key_idea_.empty() ? FirstSentence(answer_) : key_idea_;
        if (sentence.compare(0, idea.size(), idea) == 0) {
            sentence = sentence.substr(idea.size());
            size_t start = sentence.find_first_not_of(' ');
            sentence = start == std::string::npos ? "" : sentence.substr(start);
        }
        if (!sentence.empty()) {
            SetCaption(sentence);
        }
    } else {
        // System messages: Wi-Fi setup instructions, errors.
        system_text_ = text;
        system_from_status_ = false;
    }
    UpdateLayout();
}

void BuddyDisplay::RemoveChatMessage(const char* role, const char* content) {
    DisplayLockGuard lock(this);
    if (content != nullptr && system_text_ == content) {
        system_text_.clear();
        UpdateLayout();
    }
}

void BuddyDisplay::ClearChatMessages() {
    if (face_ == nullptr) {
        return;
    }
    DisplayLockGuard lock(this);
    question_.clear();
    answer_.clear();
    system_text_.clear();
    lv_label_set_text(caption_label_, "");
    UpdateLayout();
}

void BuddyDisplay::SetServerScreen(const char* json) {
    if (face_ == nullptr || json == nullptr) {
        return;
    }
    cJSON* root = cJSON_Parse(json);
    if (root == nullptr) {
        return;
    }
    DisplayLockGuard lock(this);
    std::string event = JsonString(root, "event");
    if (event == "state") {
        const cJSON* learner = cJSON_GetObjectItem(root, "learner");
        learner_name_ = cJSON_IsObject(learner) ? JsonString(learner, "first_name") : "";
        subject_ = JsonString(root, "subject");
    } else if (event == "show" && JsonString(root, "screen") == "answer") {
        const cJSON* topic = cJSON_GetObjectItem(root, "topic");
        topic_title_ = cJSON_IsObject(topic) ? JsonString(topic, "title") : "";
        key_idea_ = JsonString(root, "key_idea");
        const cJSON* visual = cJSON_GetObjectItem(root, "visual");
        animation_ = cJSON_IsObject(visual) ? JsonString(visual, "animation") : "";
        std::string subject = JsonString(root, "subject");
        if (!subject.empty()) {
            subject_ = subject;
        }
        BuildStage();
    }
    cJSON_Delete(root);
    UpdateLayout();
}

void BuddyDisplay::SetTheme(Theme* theme) {
    // The Buddy screen keeps its own colours; just remember the theme.
    Display::SetTheme(theme);
}

void BuddyDisplay::SetHideSubtitle(bool hide) { hide_subtitle_ = hide; }

#endif  // CONFIG_BUDDY_SCREEN
