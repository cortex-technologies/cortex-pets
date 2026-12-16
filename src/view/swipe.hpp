#pragma once

namespace pets::view {

enum class SwipeStep { None, Next, Previous };

class Swipe {
public:
    SwipeStep scroll(double pixels_x, double pixels_y, double angle_x, double angle_y, double now);

private:
    double sum_ = 0;
    bool locked_ = false;
    bool has_horizontal_ = false;
    double last_horizontal_ = 0;
};

}
