// SPDX-License-Identifier: GPL-3.0-or-later
#include "touch_gestures.hpp"

#include <algorithm>
#include <cmath>

namespace o1602::app {

using Kind = TouchOutput::Kind;

TouchGestures::Finger* TouchGestures::find(std::uint64_t id) noexcept {
    for (Finger& f : m_fingers) {
        if (f.down && f.id == id) {
            return &f;
        }
    }
    return nullptr;
}

bool TouchGestures::slipped(double x, double y) const noexcept {
    return std::hypot(x - m_start_x, y - m_start_y) > m_tolerance;
}

void TouchGestures::press_left(std::vector<TouchOutput>& out, std::uint8_t clicks) {
    out.push_back({.kind = Kind::LeftDown, .x = m_start_x, .y = m_start_y, .clicks = clicks});
    m_state = State::Left;
}

std::vector<TouchOutput> TouchGestures::down(std::uint64_t finger, double x, double y, TouchTarget target,
                                             std::uint64_t now_ms) {
    std::vector<TouchOutput> out;
    if (m_fingers[0].down && m_fingers[1].down) {
        ++m_others;  // a third finger, or the palm
        return out;
    }
    Finger& f = m_fingers[0].down ? m_fingers[1] : m_fingers[0];
    f = Finger{finger, true, x, y};
    switch (m_state) {
        case State::Idle:
            m_state = State::Pending;
            m_target = target;
            m_start_x = x;
            m_start_y = y;
            m_start_ms = now_ms;
            m_held = false;
            out.push_back({.kind = Kind::Move, .x = x, .y = y});
            break;
        case State::Pending:
            m_tapped = false;
            if (m_target == TouchTarget::Window) {
                m_state = State::Wheel;
            } else {
                m_state = State::Two;
                out.push_back({.kind = Kind::PanBegin, .x = m_start_x, .y = m_start_y});
            }
            break;
        case State::Pan:
            m_state = State::Two;  // the map is held already
            break;
        case State::Left:
        case State::Two:
        case State::Wheel:
        case State::Done:
            break;  // what is being drawn goes on
    }
    return out;
}

std::vector<TouchOutput> TouchGestures::move(std::uint64_t finger, double x, double y, std::uint64_t now_ms) {
    std::vector<TouchOutput> out;
    Finger* f = find(finger);
    if (f == nullptr) {
        return out;
    }
    const std::array<Finger, 2> before = m_fingers;
    f->x = x;
    f->y = y;
    const bool first = f == &m_fingers[0];
    switch (m_state) {
        case State::Pending:
            if (!slipped(x, y)) {
                break;
            }
            m_tapped = false;
            if (m_target == TouchTarget::Map && !m_held && now_ms - m_start_ms < kHoldMs) {
                m_state = State::Pan;
                out.push_back({.kind = Kind::PanBegin, .x = m_start_x, .y = m_start_y});
                out.push_back({.kind = Kind::PanMove, .x = x, .y = y, .dx = x - m_start_x, .dy = y - m_start_y});
            } else {
                press_left(out, 1);
                out.push_back({.kind = Kind::Move, .x = x, .y = y});
            }
            break;
        case State::Left:
            if (first) {
                out.push_back({.kind = Kind::Move, .x = x, .y = y});
            }
            break;
        case State::Pan:
            out.push_back({.kind = Kind::PanMove, .x = x, .y = y, .dx = x - before[0].x, .dy = y - before[0].y});
            break;
        case State::Two:
        case State::Wheel: {
            const double cx = (m_fingers[0].x + m_fingers[1].x) / 2.0;
            const double cy = (m_fingers[0].y + m_fingers[1].y) / 2.0;
            const double dx = cx - (before[0].x + before[1].x) / 2.0;
            const double dy = cy - (before[0].y + before[1].y) / 2.0;
            if (m_state == State::Wheel) {
                out.push_back({.kind = Kind::Wheel,
                               .x = m_start_x,
                               .y = m_start_y,
                               .amount = dy / std::max(m_tolerance * kWheelStep, 1.0)});
                break;
            }
            out.push_back({.kind = Kind::PanMove, .x = cx, .y = cy, .dx = dx, .dy = dy});
            // Fingers almost on each other: a pixel would be a large part of their distance.
            const double least = std::max(m_tolerance, 1.0);
            const double was = std::max(std::hypot(before[1].x - before[0].x, before[1].y - before[0].y), least);
            const double is =
                std::max(std::hypot(m_fingers[1].x - m_fingers[0].x, m_fingers[1].y - m_fingers[0].y), least);
            if (is != was) {
                out.push_back({.kind = Kind::Zoom, .x = cx, .y = cy, .amount = kZoomPerDoubling * std::log2(is / was)});
            }
            break;
        }
        case State::Idle:
        case State::Done:
            break;
    }
    return out;
}

std::vector<TouchOutput> TouchGestures::up(std::uint64_t finger, double x, double y, std::uint64_t now_ms) {
    std::vector<TouchOutput> out;
    Finger* f = find(finger);
    if (f == nullptr) {
        m_others -= m_others > 0 ? 1U : 0U;
    } else {
        const bool first = f == &m_fingers[0];
        f->down = false;
        switch (m_state) {
            case State::Pending: {
                const bool held = m_held || now_ms - m_start_ms >= kHoldMs;
                if (held && m_target != TouchTarget::Window) {
                    m_tapped = false;
                    out.push_back({.kind = Kind::RightClick, .x = m_start_x, .y = m_start_y});
                } else {
                    // A second tap may land a little beside the first.
                    const bool twice = m_tapped && m_start_ms - m_tap_ms <= kDoubleTapMs &&
                                       std::hypot(m_start_x - m_tap_x, m_start_y - m_tap_y) <= 2.0 * m_tolerance;
                    press_left(out, twice ? 2 : 1);
                    out.push_back({.kind = Kind::LeftUp,
                                   .x = m_start_x,
                                   .y = m_start_y,
                                   .clicks = static_cast<std::uint8_t>(twice ? 2 : 1)});
                    m_tapped = !twice;
                    m_tap_x = m_start_x;
                    m_tap_y = m_start_y;
                    m_tap_ms = now_ms;
                }
                m_state = State::Done;
                break;
            }
            case State::Left:
                if (first) {
                    out.push_back({.kind = Kind::LeftUp, .x = x, .y = y});
                    m_state = State::Done;
                }
                break;
            case State::Pan:
            case State::Two:
                // The finger left over does not go on: lifting two is never quite at once, and the
                // map would jump.
                out.push_back({.kind = Kind::PanEnd, .x = x, .y = y});
                m_state = State::Done;
                break;
            case State::Wheel:
                m_state = State::Done;
                break;
            case State::Idle:
            case State::Done:
                break;
        }
    }
    if (!m_fingers[0].down && !m_fingers[1].down && m_others == 0) {
        m_state = State::Idle;
    }
    return out;
}

std::vector<TouchOutput> TouchGestures::frame(std::uint64_t now_ms) {
    std::vector<TouchOutput> out;
    if (m_state == State::Pending && m_target == TouchTarget::Window && now_ms - m_start_ms >= kSecondFingerMs) {
        m_tapped = false;
        press_left(out, 1);
    } else if (m_state == State::Pending && m_target != TouchTarget::Window && !m_held &&
               now_ms - m_start_ms >= kHoldMs) {
        m_held = true;
        out.push_back({.kind = Kind::Hold, .x = m_start_x, .y = m_start_y});
    }
    return out;
}

std::vector<TouchOutput> TouchGestures::cancel() {
    std::vector<TouchOutput> out;
    if (m_state == State::Left) {
        out.push_back({.kind = Kind::LeftUp, .x = m_fingers[0].x, .y = m_fingers[0].y});
    } else if (m_state == State::Pan || m_state == State::Two) {
        out.push_back({.kind = Kind::PanEnd, .x = m_fingers[0].x, .y = m_fingers[0].y});
    }
    m_fingers = {};
    m_others = 0;
    m_tapped = false;
    m_state = State::Idle;
    return out;
}

}  // namespace o1602::app
