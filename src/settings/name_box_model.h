// The name box as a pure state machine: controller, keyboard and mouse in, text
// and state out. No ImGui or SDK types, so it is tested on its own
// (tests/core/test_name_box.cpp).

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "settings/page_model.h"

namespace wwe::settings {

// One frame of input.
struct NameInput {
  Pad pad;                // real controllers only: the keyboard types
  bool held = false;      // any button or bound key is still down
  std::u16string typed;   // characters typed this frame
  bool backspace = false;  // pressed or repeating
  bool enter = false;
  bool escape = false;
  int clicked = -1;  // the key under a mouse click
};

class NameBoxModel {
 public:
  enum class State { kOpen, kAccepted, kCancelled };

  static constexpr int kColumns = 10, kCharRows = 4;
  static constexpr int kChars = kColumns * kCharRows;
  // The wide keys of the last row.
  static constexpr int kShift = kChars, kSpace = kChars + 1, kDelete = kChars + 2,
                       kDone = kChars + 3, kKeys = kChars + 4;
  static constexpr uint16_t kX = 0x4000, kY = 0x8000;
  // Waiting for a release never outlasts this, should the game stop polling the pad.
  static constexpr uint64_t kReleaseMs = 2000;
  static constexpr uint64_t kRepeatDelayMs = 400, kRepeatMs = 110;

  NameBoxModel(std::u16string text, size_t max_length, uint64_t now_ms)
      : text_(std::move(text)), max_length_(max_length), wait_since_ms_(now_ms) {
    if (text_.size() > max_length_) text_.resize(max_length_);
  }

  // kOpen until the box was answered and every button is released, so the game
  // never sees the press that answered it.
  State Update(const NameInput& input, uint64_t now_ms) {
    const uint16_t held = Held(input.pad);
    if (waiting_release_) {
      if ((input.held || held) && now_ms - wait_since_ms_ < kReleaseMs) return State::kOpen;
      waiting_release_ = false;
      last_ = held;
      if (answer_ != State::kOpen) done_ = true;
      return done_ ? answer_ : State::kOpen;
    }
    if (done_) return answer_;

    for (char16_t c : input.typed) Type(c);
    if (input.backspace) Delete();

    uint16_t pressed = held & uint16_t(~last_);
    if (held != last_) {
      repeat_at_ms_ = now_ms + kRepeatDelayMs;
    } else if ((held & kRepeats) && now_ms >= repeat_at_ms_) {
      pressed |= held & kRepeats;
      repeat_at_ms_ = now_ms + kRepeatMs;
    }
    last_ = held;
    if (pressed & PageModel::kUp) MoveRow(-1);
    if (pressed & PageModel::kDown) MoveRow(1);
    if (pressed & PageModel::kLeft) MoveColumn(-1);
    if (pressed & PageModel::kRight) MoveColumn(1);
    if (pressed & kX) Delete();
    if (pressed & kY) Type(u' ');
    if (pressed & (PageModel::kLB | PageModel::kRB)) upper_ = !upper_;

    bool done = input.enter || (pressed & PageModel::kStart);
    if (pressed & PageModel::kA) done |= Press(key_);
    if (input.clicked >= 0 && input.clicked < kKeys) {
      key_ = input.clicked;
      done |= Press(key_);
    }
    if (input.escape || (pressed & PageModel::kB)) {
      Answer(State::kCancelled, now_ms);
    } else if (done && can_accept()) {
      Answer(State::kAccepted, now_ms);
    }
    return State::kOpen;
  }

  // False once answered: the box is gone and only waits for the release.
  bool visible() const { return answer_ == State::kOpen; }
  const std::u16string& text() const { return text_; }
  size_t max_length() const { return max_length_; }
  int key() const { return key_; }
  bool upper() const { return upper_; }
  // The game has no name for a superstar without one.
  bool can_accept() const { return text_.find_first_not_of(u' ') != std::u16string::npos; }

  // The character a key of the first rows types.
  char KeyChar(int key) const {
    constexpr std::string_view kKeysText = "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM.'!";
    static_assert(kKeysText.size() == size_t(kChars));
    const char c = kKeysText[size_t(key)];
    return !upper_ && c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c;
  }

 private:
  static constexpr uint16_t kRepeats =
      PageModel::kUp | PageModel::kDown | PageModel::kLeft | PageModel::kRight | kX;

  // Buttons plus the left stick as D-pad directions.
  static uint16_t Held(const Pad& pad) {
    uint16_t held = pad.buttons;
    if (pad.thumb_ly > PageModel::kStickDeadZone) held |= PageModel::kUp;
    if (pad.thumb_ly < -PageModel::kStickDeadZone) held |= PageModel::kDown;
    if (pad.thumb_lx < -PageModel::kStickDeadZone) held |= PageModel::kLeft;
    if (pad.thumb_lx > PageModel::kStickDeadZone) held |= PageModel::kRight;
    return held;
  }

  void Type(char16_t c) {
    // Latin letters with accents too; no control characters.
    const bool printable = (c >= 0x20 && c < 0x7F) || (c > 0xA0 && c <= 0xFF && c != 0xAD);
    if (printable && text_.size() < max_length_) text_ += c;
  }

  void Delete() {
    if (!text_.empty()) text_.pop_back();
  }

  // True for DONE.
  bool Press(int key) {
    switch (key) {
      case kShift: upper_ = !upper_; break;
      case kSpace: Type(u' '); break;
      case kDelete: Delete(); break;
      case kDone: return true;
      default: Type(char16_t(KeyChar(key))); break;
    }
    return false;
  }

  void MoveRow(int step) {
    int row = key_ < kChars ? key_ / kColumns : kCharRows;
    if (key_ < kChars) column_ = key_ % kColumns;
    row = (row + step + kCharRows + 1) % (kCharRows + 1);
    // The wide keys each sit under 2.5 columns.
    key_ = row == kCharRows ? kChars + column_ * 4 / kColumns : row * kColumns + column_;
  }

  void MoveColumn(int step) {
    if (key_ < kChars) {
      const int row = key_ / kColumns;
      column_ = (key_ % kColumns + step + kColumns) % kColumns;
      key_ = row * kColumns + column_;
    } else {
      const int wide = (key_ - kChars + step + 4) % 4;
      key_ = kChars + wide;
      column_ = (wide * kColumns + 3) / 4;
    }
  }

  void Answer(State answer, uint64_t now_ms) {
    answer_ = answer;
    waiting_release_ = true;
    wait_since_ms_ = now_ms;
  }

  std::u16string text_;
  size_t max_length_;
  int key_ = kColumns;  // Q
  int column_ = 0;
  bool upper_ = true;
  uint16_t last_ = 0;
  uint64_t repeat_at_ms_ = 0;
  State answer_ = State::kOpen;
  bool done_ = false;
  bool waiting_release_ = true;  // the press that opened the box is not for it
  uint64_t wait_since_ms_;
};

}  // namespace wwe::settings
