// SPDX-License-Identifier: GPL-3.0-or-later
//
// SDL's touchscreen in the game (touch_gestures.hpp says what the fingers do): what they mean is
// pushed as SDL's own mouse events, so the windows, the map and the menus take it as from the
// mouse. Android's back button is Escape.
#pragma once

#include <SDL3/SDL.h>
#include <cstdint>
#include <vector>

#include "touch_gestures.hpp"

namespace o1602::app {

class MapInput;

class TouchInput {
public:
    TouchInput();

    /// A finger's event or the back button: true when it was one.
    bool handle(const SDL_Event& event, MapInput& input, SDL_Window* window);
    /// Every frame: a press that waited for a second finger begins.
    void frame(MapInput& input, SDL_Window* window);
    /// A finger, not a mouse, was used last.
    [[nodiscard]] bool used() const noexcept { return m_used; }

private:
    void apply(const std::vector<TouchOutput>& outputs, MapInput& input, SDL_Window* window);

    TouchGestures m_gestures;
    bool m_used = false;
};

}  // namespace o1602::app
