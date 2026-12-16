#include "check.hpp"
#include "view/swipe.hpp"

int main() {
    using namespace pets::view;

    {
        Swipe swipe;
        CHECK(swipe.scroll(-20, 0, 0, 0, 0) == SwipeStep::None);
        CHECK(swipe.scroll(-20, 0, 0, 0, .05) == SwipeStep::None);
        CHECK(swipe.scroll(-25, 0, 0, 0, .1) == SwipeStep::Next);

        Swipe fast;
        CHECK(fast.scroll(-80, 0, 0, 0, 0) == SwipeStep::Next);
        CHECK(fast.scroll(80, 0, 0, 0, 1) == SwipeStep::Previous);

        Swipe positive;
        CHECK(positive.scroll(20, 0, 0, 0, 0) == SwipeStep::None);
        CHECK(positive.scroll(20, 0, 0, 0, .05) == SwipeStep::None);
        CHECK(positive.scroll(25, 0, 0, 0, .1) == SwipeStep::Previous);

        Swipe boundary;
        CHECK(boundary.scroll(-59, 0, 0, 0, 0) == SwipeStep::None);
        CHECK(boundary.scroll(-1, 0, 0, 0, .1) == SwipeStep::Next);
    }

    {
        Swipe swipe;
        CHECK(swipe.scroll(-70, 0, 0, 0, 0) == SwipeStep::Next);
        for (int i = 1; i <= 20; ++i) {
            CHECK(swipe.scroll(-70, 0, 0, 0, i * .01) == SwipeStep::None);
        }
        CHECK(swipe.scroll(0, -100, 0, 0, .25) == SwipeStep::None);
        CHECK(swipe.scroll(-70, 0, 0, 0, .30) == SwipeStep::None);
        CHECK(swipe.scroll(-70, 0, 0, 0, .50) == SwipeStep::Next);
    }

    {
        Swipe swipe;
        CHECK(swipe.scroll(-40, 0, 0, 0, 0) == SwipeStep::None);
        CHECK(swipe.scroll(10, 10, 0, 0, .05) == SwipeStep::None);
        CHECK(swipe.scroll(-30, 0, 0, 0, .1) == SwipeStep::None);
        CHECK(swipe.scroll(-20, 0, 0, 0, .15) == SwipeStep::None);
        CHECK(swipe.scroll(-15, 0, 0, 0, .2) == SwipeStep::Next);
        CHECK(swipe.scroll(0, 100, 0, 0, 1) == SwipeStep::None);
    }

    {
        Swipe swipe;
        CHECK(swipe.scroll(-50, 0, 0, 0, 0) == SwipeStep::None);
        CHECK(swipe.scroll(30, 0, 0, 0, .05) == SwipeStep::None);
        CHECK(swipe.scroll(-10, 0, 0, 0, .1) == SwipeStep::None);
        CHECK(swipe.scroll(-30, 0, 0, 0, .15) == SwipeStep::None);
        CHECK(swipe.scroll(100, 0, 0, 0, .2) == SwipeStep::Previous);
    }

    {
        Swipe swipe;
        CHECK(swipe.scroll(0, 0, -60, 0, 0) == SwipeStep::None);
        CHECK(swipe.scroll(0, 0, -60, 0, .05) == SwipeStep::Next);
        CHECK(swipe.scroll(0, 0, 60, 0, 1) == SwipeStep::None);
        CHECK(swipe.scroll(0, 0, 60, 0, 1.05) == SwipeStep::Previous);

        Swipe pixel_over_angle;
        CHECK(pixel_over_angle.scroll(10, 0, -1000, 0, 0) == SwipeStep::None);
        CHECK(pixel_over_angle.scroll(0, 0, -119, 0, 1) == SwipeStep::None);
        CHECK(pixel_over_angle.scroll(0, 0, -1, 0, 1.05) == SwipeStep::Next);
    }

    {
        Swipe swipe;
        CHECK(swipe.scroll(-100, 0, 0, 0, 0) == SwipeStep::Next);
        CHECK(swipe.scroll(-100, 0, 0, 0, .05) == SwipeStep::None);
        CHECK(swipe.scroll(-100, 0, 0, 0, .10) == SwipeStep::None);
        CHECK(swipe.scroll(-100, 0, 0, 0, .29) == SwipeStep::Next);
        CHECK(swipe.scroll(100, 0, 0, 0, .30) == SwipeStep::None);
        CHECK(swipe.scroll(100, 0, 0, 0, .50) == SwipeStep::Previous);
    }

    {
        Swipe swipe;
        CHECK(swipe.scroll(-40, 0, 0, 0, 0) == SwipeStep::None);
        CHECK(swipe.scroll(-30, 0, 0, 0, .3) == SwipeStep::None);
        CHECK(swipe.scroll(-30, 0, 0, 0, .35) == SwipeStep::Next);

        Swipe pause;
        CHECK(pause.scroll(-40, 0, 0, 0, 0) == SwipeStep::None);
        CHECK(pause.scroll(-10, 0, 0, 0, .29) == SwipeStep::None);
        CHECK(pause.scroll(-10, 0, 0, 0, .35) == SwipeStep::Next);
    }

    return check_failures ? 1 : 0;
}
