// The box the game's keyboard requests open (naming a superstar), in the look of
// its OPTIONS screens. The game reads an idle pad while it is open: Backspace is
// also bound to B, which used to walk the menu back behind the box.

#pragma once

namespace rex::input {
class InputSystem;
}

namespace wwe::settings {

// Replaces the SDK's plain keyboard box. Call once, before the game starts.
void InstallNameBox(rex::input::InputSystem* input);

// True from the box's creation until it is answered and the buttons are
// released. Any thread.
bool NameBoxOpen();

}  // namespace wwe::settings
