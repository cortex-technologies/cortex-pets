#pragma once
#include "core/session.hpp"

#include <vector>

namespace pets::view {

struct DemoFrame {
    std::vector<Session> claude;
    std::vector<Session> cmd;
    bool finished = false;
};

DemoFrame demo_frame(double seconds);

}
