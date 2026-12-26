// SPDX-License-Identifier: GPL-3.0-or-later
#include "touch_input.hpp"

#include <algorithm>

#include "gamepad.hpp"
#include "map_input.hpp"

namespace o1602::app {

namespace {

/// How far a finger may slip and still count as still, at a display scale of 1.
constexpr double kTouchTolerance = 10.0;

double density(SDL_Window* window) {
    return std::max(static_cast<double>(SDL_GetWindowPixelDensity(window)), 0.01);
}

std::uint64_t now_ms() {
    return SDL_GetTicks();
}

SDL_Event button_event(SDL_Window* window, const TouchOutput& o, Uint8 button, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.timestamp = SDL_GetTicksNS();
    e.button.windowID = SDL_GetWindowID(window);
    e.button.which = SDL_TOUCH_MOUSEID;
    e.button.button = button;
    e.button.down = down;
    e.button.clicks = o.clicks;
    e.button.x = static_cast<float>(o.x);
    e.button.y = static_cast<float>(o.y);
    return e;
}

SDL_Event motion_event(SDL_Window* window, const TouchOutput& o) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.timestamp = SDL_GetTicksNS();
    e.motion.windowID = SDL_GetWindowID(window);
    e.motion.which = SDL_TOUCH_MOUSEID;
    e.motion.x = static_cast<float>(o.x);
    e.motion.y = static_cast<float>(o.y);
    e.motion.xrel = static_cast<float>(o.dx);
    e.motion.yrel = static_cast<float>(o.dy);
    return e;
}

void push(SDL_Event e) {
    (void)SDL_PushEvent(&e);
}

}  // namespace

TouchInput::TouchInput() {
    // The fingers' own events only: SDL's mouse for the first finger would click as well.
    (void)SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    // Android's back button comes as a key instead of closing the app.
    (void)SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
}

bool TouchInput::handle(const SDL_Event& event, MapInput& input, SDL_Window* window) {
    switch (event.type) {
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            m_used = event.button.which == SDL_TOUCH_MOUSEID;
            return false;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            if (event.key.key != SDLK_AC_BACK) {
                return false;
            }
            SDL_Event e = event;
            e.key.key = SDLK_ESCAPE;
            e.key.scancode = SDL_SCANCODE_ESCAPE;
            push(e);
            return true;
        }
        case SDL_EVENT_FINGER_CANCELED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            apply(m_gestures.cancel(), input, window);
            return event.type == SDL_EVENT_FINGER_CANCELED;
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
            break;
        default:
            return false;
    }
    if (event.tfinger.touchID == SDL_MOUSE_TOUCHID) {
        return true;  // a mouse as a finger: its own events come as well
    }
    int w = 0;
    int h = 0;
    SDL_GetWindowSize(window, &w, &h);
    // In window coordinates, as the mouse's events are.
    const double x = static_cast<double>(event.tfinger.x) * w;
    const double y = static_cast<double>(event.tfinger.y) * h;
    const double pixels = density(window);
    const std::uint64_t finger = event.tfinger.fingerID;
    if (event.type == SDL_EVENT_FINGER_DOWN) {
        m_used = true;
        m_gestures.set_tolerance(kTouchTolerance *
                                 std::max(static_cast<double>(SDL_GetWindowDisplayScale(window)), 1.0) / pixels);
        const TouchTarget target = input.window_takes_input() || !input.over_map(x * pixels, y * pixels)
                                       ? TouchTarget::Window
                                   : input.draws_on_map() ? TouchTarget::Draw
                                                          : TouchTarget::Map;
        apply(m_gestures.down(finger, x, y, target, now_ms()), input, window);
    } else if (event.type == SDL_EVENT_FINGER_MOTION) {
        apply(m_gestures.move(finger, x, y, now_ms()), input, window);
    } else {
        apply(m_gestures.up(finger, x, y, now_ms()), input, window);
    }
    return true;
}

void TouchInput::frame(MapInput& input, SDL_Window* window) {
    apply(m_gestures.frame(now_ms()), input, window);
}

void TouchInput::apply(const std::vector<TouchOutput>& outputs, MapInput& input, SDL_Window* window) {
    for (const TouchOutput& o : outputs) {
        switch (o.kind) {
            case TouchOutput::Kind::Move:
            case TouchOutput::Kind::PanMove:
                push(motion_event(window, o));
                break;
            case TouchOutput::Kind::LeftDown:
            case TouchOutput::Kind::LeftUp:
                push(button_event(window, o, SDL_BUTTON_LEFT, o.kind == TouchOutput::Kind::LeftDown));
                break;
            case TouchOutput::Kind::RightClick:
                push(button_event(window, o, SDL_BUTTON_RIGHT, true));
                push(button_event(window, o, SDL_BUTTON_RIGHT, false));
                break;
            case TouchOutput::Kind::PanBegin:
            case TouchOutput::Kind::PanEnd:
                // The middle button drags the map at once and has no click of its own.
                push(button_event(window, o, SDL_BUTTON_MIDDLE, o.kind == TouchOutput::Kind::PanBegin));
                break;
            case TouchOutput::Kind::Zoom: {
                const double pixels = density(window);
                input.zoom_at(-o.amount, o.x * pixels, o.y * pixels);
                break;
            }
            case TouchOutput::Kind::Wheel: {
                SDL_Event e{};
                e.type = SDL_EVENT_MOUSE_WHEEL;
                e.wheel.timestamp = SDL_GetTicksNS();
                e.wheel.windowID = SDL_GetWindowID(window);
                e.wheel.which = SDL_TOUCH_MOUSEID;
                e.wheel.y = static_cast<float>(o.amount);
                e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
                e.wheel.mouse_x = static_cast<float>(o.x);
                e.wheel.mouse_y = static_cast<float>(o.y);
                push(e);
                break;
            }
        }
    }
}

}  // namespace o1602::app
