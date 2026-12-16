#pragma once
#include "core/session.hpp"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace pets::view {

enum class Dot { Working, Waiting, Done, Failed, Stopped };

struct PageDot {
    Dot state = Dot::Working;
    bool current = false;
    bool pulsing = false;
};

struct Move {
    std::string from;
    std::string to;
    int direction = 1;
};

class Pages {
public:
    void update(const std::vector<Session>& sessions, double now);
    void tick(double now);
    void set_watched(bool watched, double now);
    bool next(double now);
    bool previous(double now);
    bool choose(std::size_t index, double now);
    bool asleep() const;
    std::size_t count() const;
    std::size_t current_index() const;
    const Session* current() const;
    std::vector<Session> sessions() const;
    std::vector<PageDot> dots(double now) const;
    std::optional<Move> take_move();
    std::optional<double> next_change(double now) const;

private:
    struct Page {
        Session session;
        double watched_terminal = 0;
        std::optional<double> pulse_until;
    };

    std::vector<Page> pages_;
    std::size_t current_ = 0;
    bool has_time_ = false;
    double last_time_ = 0;
    bool watched_ = false;
    bool first_update_ = true;
    std::optional<std::string> chosen_;
    std::optional<Move> move_;
    std::map<std::string, double> left_started_;

    void advance_to(double now);
    void remove_due(double now);
    void remove_current();
    void record_move(const std::string& from, const std::string& to, int direction);
    void record_left(const Page& page);
    void normalize_choice();
};

}
