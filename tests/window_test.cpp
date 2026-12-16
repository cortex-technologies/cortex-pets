#include "window/layout.hpp"

#include <iostream>

using namespace pets::window;

namespace {

int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "check failed: " << message << "\n";
        ++failures;
    }
}

void test_hit_test() {
    check(hit_test({301, 19}, 0, 1).zone == Zone::Close, "close button");
    check(hit_test({277, 19}, 0, 1).zone == Zone::Minimize, "minimize button");
    check(hit_test({301, 19}, 0, 1).zone != Zone::Minimize, "close not minimize");

    check(hit_test({17, 84}, 0, 1).zone == Zone::None, "no previous on first page");
    check(hit_test({303, 84}, 0, 1).zone == Zone::None, "no next on one page");

    check(hit_test({17, 84}, 1, 2).zone == Zone::Previous, "previous exists");
    check(hit_test({303, 84}, 0, 2).zone == Zone::Next, "next exists");
    check(hit_test({17, 84}, 1, 2).zone != Zone::Next, "previous not next");
    check(hit_test({303, 84}, 1, 2).zone == Zone::None, "no next on last page");

    for (std::size_t count : {std::size_t{2}, std::size_t{6}}) {
        for (std::size_t i = 0; i < count; ++i) {
            QPointF center = dot_rect(i, count).center();
            Hit hit = hit_test(center, 0, count);
            check(hit.zone == Zone::Dot && hit.dot == i, "dot hit");
        }
    }
    check(hit_test(dot_rect(0, 2).center(), 0, 1).zone == Zone::None, "one page no dots");
    check(hit_test(dot_rect(0, 7).center(), 0, 7).zone == Zone::None, "seven pages no dots");
    check(hit_test(dot_rect(6, 6).center() + QPointF{0, 11}, 0, 6).zone == Zone::None, "dot box height");
    check(dot_rect(1, 1).isNull(), "out of range dot rect");
}

}

int main() {
    test_hit_test();
    if (failures)
        return 1;
    return 0;
}
