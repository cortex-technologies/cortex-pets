#pragma once
#include "core/session.hpp"

#include <string>
#include <vector>

namespace pets::view {

struct Label {
    std::string headline;
    std::string said;
    std::string foot;
    std::string name;
    std::string time;
};

Label page_label(const Session& session, const std::vector<Session>& pages, double now);
Label sleeping_label();

}
