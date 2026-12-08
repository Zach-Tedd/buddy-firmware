#ifndef BUDDY_DISPLAY_H
#define BUDDY_DISPLAY_H

#include "display/lcd_display.h"

#include <string>

// The Buddy screen for the K10: a dark "Glow" layout with Buddy's face, a
// sound wave while listening, and the answer as wrapped text that moves
// upwards as Buddy speaks. Selected with CONFIG_BUDDY_SCREEN.
class BuddyDisplay : public SpiLcdDisplay {
public:
    BuddyDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel, int width,
                 int height, int offset_x, int offset_y, bool mirror_x, bool mirror_y,
                 bool swap_xy);

    void SetupUI() override;
    void SetStatus(const char* status) override;
    bool SetEmotion(const char* emotion) override;
    void SetChatMessage(const char* role, const char* content) override;
    void RemoveChatMessage(const char* role, const char* content) override;
    void ClearChatMessages() override;
    void SetTheme(Theme* theme) override;
    void SetHideSubtitle(bool hide) override;

private:
    lv_obj_t* face_ = nullptr;
    lv_obj_t* eyes_ = nullptr;
    lv_obj_t* eye_left_ = nullptr;
    lv_obj_t* eye_right_ = nullptr;
    lv_obj_t* hint_label_ = nullptr;
    lv_obj_t* wave_ = nullptr;
    lv_obj_t* text_box_ = nullptr;
    lv_obj_t* question_label_ = nullptr;
    lv_obj_t* answer_label_ = nullptr;

    std::string question_;
    std::string answer_;
    bool face_small_ = false;
    int face_size_ = 0;
    int eye_height_ = 0;

    void UpdateLayout();
    void MoveFace(bool small);
    void SetFaceGeometry(int size, int center_y);
    void ShowText();
    static void FaceAnimCb(void* var, int32_t value);
    static void BlinkAnimCb(void* var, int32_t value);
    static void BarAnimCb(void* var, int32_t value);
};

#endif  // BUDDY_DISPLAY_H
