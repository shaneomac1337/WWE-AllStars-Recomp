#include <catch_amalgamated.hpp>

#include "settings/name_box_model.h"

using wwe::settings::NameBoxModel;
using wwe::settings::NameInput;
using wwe::settings::Pad;
using wwe::settings::PageModel;
using State = NameBoxModel::State;

namespace {

NameInput Press(uint16_t buttons) {
  NameInput in;
  in.pad = Pad{buttons, 0, 0};
  in.held = buttons != 0;
  return in;
}
NameInput Typed(std::u16string text) {
  NameInput in;
  in.typed = std::move(text);
  return in;
}
const NameInput kIdle;

struct Box {
  explicit Box(std::u16string text = u"", size_t max = 12) : model(std::move(text), max, 0) {
    Step(kIdle);
  }
  State Step(const NameInput& in) { return model.Update(in, now += 16); }
  State Tap(uint16_t buttons) {
    Step(Press(buttons));
    return Step(kIdle);
  }
  NameBoxModel model;
  uint64_t now = 0;
};

}  // namespace

TEST_CASE("the press that opened the name box does nothing in it", "[name_box]") {
  NameBoxModel model(u"", 12, 0);
  NameInput in = Press(PageModel::kA);
  in.typed = u"k";  // K is bound to A and repeats
  REQUIRE(model.Update(in, 16) == State::kOpen);
  REQUIRE(model.Update(in, 600) == State::kOpen);
  model.Update(kIdle, 616);
  REQUIRE(model.text().empty());
  model.Update(Typed(u"K"), 632);
  REQUIRE(model.text() == u"K");
}

TEST_CASE("backspace deletes a character and keeps the name box open", "[name_box]") {
  Box box;
  box.Step(Typed(u"Bibi"));
  NameInput in;
  in.backspace = true;
  in.held = true;  // bound to B, which must not cancel
  REQUIRE(box.Step(in) == State::kOpen);
  REQUIRE(box.Step(kIdle) == State::kOpen);
  REQUIRE(box.model.visible());
  REQUIRE(box.model.text() == u"Bib");
  for (int i = 0; i < 5; ++i) box.Step(in);
  REQUIRE(box.model.text().empty());
  REQUIRE(box.model.visible());
}

TEST_CASE("the name box answers only once every button is released", "[name_box]") {
  Box box(u"Rock");
  NameInput enter;
  enter.enter = true;
  enter.held = true;
  REQUIRE(box.Step(enter) == State::kOpen);
  REQUIRE_FALSE(box.model.visible());
  enter.enter = false;
  REQUIRE(box.Step(enter) == State::kOpen);
  REQUIRE(box.Step(kIdle) == State::kAccepted);
  REQUIRE(box.Step(kIdle) == State::kAccepted);

  Box cancelled(u"Rock");
  REQUIRE(cancelled.Step(Press(PageModel::kB)) == State::kOpen);
  REQUIRE(cancelled.Step(kIdle) == State::kCancelled);
}

TEST_CASE("a pad the game stopped polling cannot lock the name box", "[name_box]") {
  Box box(u"Rock");
  box.Step(Press(PageModel::kStart));
  box.now += NameBoxModel::kReleaseMs;
  REQUIRE(box.Step(Press(PageModel::kStart)) == State::kAccepted);
}

TEST_CASE("a blank name is not accepted", "[name_box]") {
  Box box;
  REQUIRE(box.Tap(PageModel::kStart) == State::kOpen);
  REQUIRE(box.model.visible());
  box.Tap(NameBoxModel::kY);
  box.Tap(PageModel::kStart);
  REQUIRE(box.model.visible());
}

TEST_CASE("the name box stops at the game's length and skips odd characters", "[name_box]") {
  Box box(u"", 4);
  box.Step(Typed(u"\b\r\u4e2dA\u00e9BCD"));
  REQUIRE(box.model.text() == u"A\u00e9BC");
  REQUIRE(Box(u"TooLong", 4).model.text() == u"TooL");
}

TEST_CASE("the controller types on the name box's keys", "[name_box]") {
  Box box;
  box.Tap(PageModel::kA);  // Q
  box.Tap(PageModel::kRight);
  box.Tap(PageModel::kA);  // W
  box.Tap(PageModel::kLB);
  box.Tap(PageModel::kDown);
  box.Tap(PageModel::kA);  // s
  REQUIRE(box.model.text() == u"QWs");
  box.Tap(NameBoxModel::kX);
  REQUIRE(box.model.text() == u"QW");
  box.Tap(PageModel::kLeft);
  box.Tap(PageModel::kLeft);  // wraps to the row's end
  REQUIRE(box.model.KeyChar(box.model.key()) == '-');
  box.Tap(PageModel::kDown);
  box.Tap(PageModel::kDown);
  REQUIRE(box.model.key() == NameBoxModel::kDone);
  box.Step(Press(PageModel::kA));
  REQUIRE(box.Step(kIdle) == State::kAccepted);
}

TEST_CASE("the name box's cursor stays on the keys and comes back to its column", "[name_box]") {
  Box box;
  for (int i = 0; i < 3; ++i) box.Tap(PageModel::kRight);
  const int start = box.model.key();
  for (int i = 0; i < 5; ++i) box.Tap(PageModel::kDown);
  REQUIRE(box.model.key() == start);
  for (uint16_t way : {PageModel::kUp, PageModel::kLeft, PageModel::kDown, PageModel::kRight}) {
    for (int i = 0; i < 23; ++i) {
      box.Tap(way);
      REQUIRE(box.model.key() >= 0);
      REQUIRE(box.model.key() < NameBoxModel::kKeys);
    }
  }
}

TEST_CASE("a held direction repeats and a held A does not", "[name_box]") {
  Box box;
  const int start = box.model.key();
  box.Step(Press(PageModel::kRight));
  box.now += NameBoxModel::kRepeatDelayMs;
  box.Step(Press(PageModel::kRight));
  REQUIRE(box.model.key() == start + 2);
  box.Step(kIdle);
  box.Step(Press(PageModel::kA));
  box.now += 1000;
  box.Step(Press(PageModel::kA));
  REQUIRE(box.model.text().size() == 1);
}
