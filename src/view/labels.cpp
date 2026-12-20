#include "view/labels.hpp"

#include <cmath>
#include <cstdio>
#include <string>

namespace pets::view {
namespace {

std::string format_duration(double started, double ended, double now) {
    double end = ended != 0 ? ended : now;
    double took = end - started;
    if (took < 0) {
        took = 0;
    }
    long long total = static_cast<long long>(std::floor(took));
    long long hours = total / 3600;
    long long minutes = (total % 3600) / 60;
    long long seconds = total % 60;
    char buffer[64];
    if (hours > 0) {
        std::snprintf(buffer, sizeof(buffer), "%lld:%02lld:%02lld", hours, minutes, seconds);
    } else {
        std::snprintf(buffer, sizeof(buffer), "%lld:%02lld", minutes, seconds);
    }
    return buffer;
}

std::string headline_for(const Session& session) {
    if (session.state == "working") {
        return session.step.empty() ? "Thinking" : session.step;
    }
    if (session.state == "waiting") {
        return "Waiting for you";
    }
    if (session.state == "done") {
        return "All done!";
    }
    if (session.state == "failed") {
        return "Stopped before finishing";
    }
    if (session.state == "stopped") {
        return "Stopped";
    }
    return session.step.empty() ? "Thinking" : session.step;
}

std::string name_for(const Session& session, const std::vector<Session>& pages) {
    std::string base = session.project.empty() ? "Session" : session.project;
    bool another = false;
    for (const auto& page : pages) {
        if (page.id != session.id && page.project == session.project) {
            another = true;
            break;
        }
    }
    if (!another) {
        return base;
    }
    if (!session.title.empty()) {
        return base + ": " + session.title;
    }
    std::size_t position = 0;
    bool found = false;
    std::size_t count = 0;
    for (const auto& page : pages) {
        if (page.project != session.project) {
            continue;
        }
        ++count;
        if (page.id == session.id && !found) {
            position = count;
            found = true;
        }
    }
    if (!found) {
        position = count + 1;
    }
    return base + " " + std::to_string(position);
}

}

Label page_label(const Session& session, const std::vector<Session>& pages, double now) {
    Label label;
    label.headline = headline_for(session);
    label.said = session.said.empty() ? "Nothing to report yet." : session.said;
    label.name = name_for(session, pages);
    label.time = format_duration(session.started, session.ended, now);
    std::string foot = label.name + " \xC2\xB7 " + label.time;
    foot += " \xC2\xB7 " + std::to_string(session.steps) + (session.steps == 1 ? " step" : " steps");
    std::size_t helpers = session.helpers.size();
    if (helpers > 0) {
        foot += " \xC2\xB7 " + std::to_string(helpers) + (helpers == 1 ? " helper" : " helpers");
    }
    label.foot = foot;
    return label;
}

Label sleeping_label() {
    return Label{"Sleeping", "Waiting for the next prompt", "", "", ""};
}

}
