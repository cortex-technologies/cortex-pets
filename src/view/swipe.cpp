#include "view/swipe.hpp"

#include <cmath>

namespace pets::view {

SwipeStep Swipe::scroll(double pixels_x, double pixels_y, double angle_x, double angle_y, double now) {
    double x;
    double y;
    double threshold;
    if (pixels_x != 0 || pixels_y != 0) {
        x = pixels_x;
        y = pixels_y;
        threshold = 60;
    } else {
        x = angle_x;
        y = angle_y;
        threshold = 120;
    }
    if (std::abs(x) <= std::abs(y)) {
        sum_ = 0;
        return SwipeStep::None;
    }
    if (locked_) {
        if (has_horizontal_ && now - last_horizontal_ >= .18) {
            locked_ = false;
            sum_ = 0;
        } else {
            last_horizontal_ = now;
            has_horizontal_ = true;
            sum_ = 0;
            return SwipeStep::None;
        }
    }
    if (sum_ != 0 && has_horizontal_ && now - last_horizontal_ >= .3) {
        sum_ = 0;
    }
    if (sum_ != 0 && ((sum_ < 0) != (x < 0))) {
        sum_ = x;
    } else {
        sum_ += x;
    }
    last_horizontal_ = now;
    has_horizontal_ = true;
    if (sum_ <= -threshold) {
        sum_ = 0;
        locked_ = true;
        return SwipeStep::Next;
    }
    if (sum_ >= threshold) {
        sum_ = 0;
        locked_ = true;
        return SwipeStep::Previous;
    }
    return SwipeStep::None;
}

}
