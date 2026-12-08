#ifndef BUDDY_DISPLAY_H
#define BUDDY_DISPLAY_H

#include "display/lcd_display.h"

#include <string>

// The Buddy screen for the K10 (CONFIG_BUDDY_SCREEN). Every conversation
// follows the same beats, each with its own layout:
//   Welcome   - idle: who Buddy is, what it helps with, an example question
//   Listening - Buddy's face and a sound wave
//   Asked     - the learner's question shown back while Buddy thinks
//   Answer    - topic, animation, the key idea and the sentence being spoken
//   Next      - after an answer: the key idea stays, Buddy listens again
// Labels at the top-right edge, next to the K10's two side buttons, say what
// the buttons do on each screen.
class BuddyDisplay : public SpiLcdDisplay {
public:
    BuddyDisplay(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_handle_t panel, int width,
                 int height, int offset_x, int offset_y, bool mirror_x, bool mirror_y,
                 bool swap_xy);
    ~BuddyDisplay();

    void SetupUI() override;
    void SetStatus(const char* status) override;
    bool SetEmotion(const char* emotion) override;
    void SetChatMessage(const char* role, const char* content) override;
    void RemoveChatMessage(const char* role, const char* content) override;
    void ClearChatMessages() override;
    void SetServerScreen(const char* json) override;
    void SetTheme(Theme* theme) override;
    void SetHideSubtitle(bool hide) override;

private:
    enum class Mode { kWelcome, kListening, kAsked, kAnswer, kNext, kSystem };

    // Shared
    lv_obj_t* head_label_ = nullptr;
    lv_obj_t* tab_a_ = nullptr;
    lv_obj_t* tab_a_label_ = nullptr;
    lv_obj_t* face_ = nullptr;
    lv_obj_t* eyes_ = nullptr;
    lv_obj_t* eye_left_ = nullptr;
    lv_obj_t* eye_right_ = nullptr;
    lv_obj_t* wave_ = nullptr;
    // Welcome
    lv_obj_t* welcome_title_ = nullptr;
    lv_obj_t* welcome_body_ = nullptr;
    lv_obj_t* try_card_ = nullptr;
    lv_obj_t* try_label_ = nullptr;
    lv_timer_t* try_timer_ = nullptr;
    int try_index_ = 0;
    // Listening, Asked
    lv_obj_t* prompt_label_ = nullptr;
    lv_obj_t* asked_small_ = nullptr;
    lv_obj_t* question_label_ = nullptr;
    lv_obj_t* thinking_ = nullptr;
    // Answer, Next
    lv_obj_t* chip_label_ = nullptr;
    lv_obj_t* stage_ = nullptr;
    lv_obj_t* key_title_ = nullptr;
    lv_obj_t* key_body_ = nullptr;
    lv_obj_t* caption_label_ = nullptr;
    // System messages (Wi-Fi setup, errors)
    lv_obj_t* system_label_ = nullptr;

    Mode mode_ = Mode::kSystem;
    std::string learner_name_;
    std::string subject_;
    std::string question_;
    std::string answer_;       // everything said so far in this answer
    std::string topic_title_;  // from the server's answer screen
    std::string key_idea_;
    std::string animation_;
    std::string system_text_;
    bool system_from_status_ = false;  // a start-up status, not a message
    bool answered_ = false;
    int face_size_ = 0;
    int eye_height_ = 0;

    void UpdateLayout();
    void ShowMode(Mode mode);
    void PlaceFace(int size, int x, int y);
    void ShowKeyIdea(int y);
    void BuildStage();
    void BuildMixture();
    void BuildFractionParts();
    void SetCaption(const std::string& sentence);
    void SetTab(const char* text);
    std::string SubjectTitle() const;
    static void BlinkAnimCb(void* var, int32_t value);
    static void TryTimerCb(lv_timer_t* timer);
};

#endif  // BUDDY_DISPLAY_H
