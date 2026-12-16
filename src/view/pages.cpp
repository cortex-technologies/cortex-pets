#include "view/pages.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace pets::view {
namespace {

bool terminal(const std::string& state) {
    return state == "done" || state == "failed" || state == "stopped";
}

double watched_limit(const std::string& state) {
    if (state == "done") {
        return 6;
    }
    if (state == "failed") {
        return 8;
    }
    if (state == "stopped") {
        return 2;
    }
    return std::numeric_limits<double>::infinity();
}

Dot dot_for(const std::string& state) {
    if (state == "waiting") {
        return Dot::Waiting;
    }
    if (state == "done") {
        return Dot::Done;
    }
    if (state == "failed") {
        return Dot::Failed;
    }
    if (state == "stopped") {
        return Dot::Stopped;
    }
    return Dot::Working;
}

}

void Pages::advance_to(double now) {
    if (!has_time_) {
        has_time_ = true;
        last_time_ = now;
        return;
    }
    double dt = now - last_time_;
    if (dt > 0 && watched_ && current_ < pages_.size() && terminal(pages_[current_].session.state)) {
        pages_[current_].watched_terminal += dt;
    }
    last_time_ = now;
    for (auto& page : pages_) {
        if (page.pulse_until && *page.pulse_until <= now) {
            page.pulse_until.reset();
        }
    }
}

void Pages::record_move(const std::string& from, const std::string& to, int direction) {
    move_ = Move{from, to, direction};
}

void Pages::record_left(const Page& page) {
    left_started_[page.session.id] = page.session.started;
}

void Pages::remove_current() {
    if (current_ >= pages_.size()) {
        return;
    }
    std::string old_id = pages_[current_].session.id;
    record_left(pages_[current_]);
    std::size_t old_index = current_;
    pages_.erase(pages_.begin() + static_cast<std::ptrdiff_t>(old_index));
    if (pages_.empty()) {
        current_ = 0;
        return;
    }
    std::size_t new_index;
    int direction;
    if (old_index < pages_.size()) {
        new_index = old_index;
        direction = 1;
    } else {
        new_index = pages_.size() - 1;
        direction = -1;
    }
    current_ = new_index;
    record_move(old_id, pages_[new_index].session.id, direction);
}

void Pages::remove_due(double now) {
    for (std::size_t i = 0; i < pages_.size();) {
        if (i == current_) {
            ++i;
            continue;
        }
        const std::string& state = pages_[i].session.state;
        if ((state == "done" || state == "stopped") && now - pages_[i].session.ended >= 60) {
            record_left(pages_[i]);
            pages_.erase(pages_.begin() + static_cast<std::ptrdiff_t>(i));
            if (i < current_) {
                --current_;
            }
        } else {
            ++i;
        }
    }
    while (current_ < pages_.size() && !pages_.empty()) {
        const std::string& state = pages_[current_].session.state;
        if (!terminal(state) || pages_[current_].watched_terminal < watched_limit(state)) {
            break;
        }
        remove_current();
        if (pages_.empty()) {
            break;
        }
    }
    if (pages_.empty()) {
        current_ = 0;
    }
}

void Pages::normalize_choice() {
    if (!chosen_) {
        return;
    }
    if (current_ >= pages_.size() || pages_[current_].session.id != *chosen_ ||
        terminal(pages_[current_].session.state)) {
        chosen_.reset();
    }
}

void Pages::update(const std::vector<Session>& sessions, double now) {
    advance_to(now);
    remove_due(now);
    bool first = first_update_;
    first_update_ = false;

    auto incoming_for = [&](const std::string& id) -> const Session* {
        for (const auto& session : sessions) {
            if (session.id == id) {
                return &session;
            }
        }
        return nullptr;
    };

    std::vector<std::string> missing_working;
    for (auto& page : pages_) {
        const Session* incoming = incoming_for(page.session.id);
        if (!incoming) {
            if (!terminal(page.session.state)) {
                missing_working.push_back(page.session.id);
            }
            continue;
        }
        bool was_terminal = terminal(page.session.state);
        bool now_terminal = terminal(incoming->state);
        bool started_changed = incoming->started != page.session.started;
        page.session = *incoming;
        if (!was_terminal || !now_terminal || started_changed) {
            page.watched_terminal = 0;
        }
    }

    for (std::size_t i = 0; i < pages_.size();) {
        if (i != current_ &&
            std::find(missing_working.begin(), missing_working.end(), pages_[i].session.id) != missing_working.end()) {
            record_left(pages_[i]);
            pages_.erase(pages_.begin() + static_cast<std::ptrdiff_t>(i));
            if (i < current_) {
                --current_;
            }
        } else {
            ++i;
        }
    }
    if (!pages_.empty() && current_ < pages_.size() &&
        std::find(missing_working.begin(), missing_working.end(), pages_[current_].session.id) !=
            missing_working.end()) {
        remove_current();
    }
    normalize_choice();

    bool had_current = !pages_.empty();
    std::size_t old_current = current_;
    std::string old_current_id = had_current ? pages_[current_].session.id : std::string();
    std::size_t old_count = pages_.size();

    std::vector<std::string> existing_ids;
    for (const auto& page : pages_) {
        existing_ids.push_back(page.session.id);
    }

    std::vector<std::size_t> new_working;
    std::vector<std::size_t> new_terminal;
    for (const auto& session : sessions) {
        if (std::find(existing_ids.begin(), existing_ids.end(), session.id) != existing_ids.end()) {
            continue;
        }
        auto left = left_started_.find(session.id);
        if (left != left_started_.end() && terminal(session.state) && left->second == session.started) {
            continue;
        }
        if (first && (session.state == "done" || session.state == "stopped") && now - session.ended > 10) {
            left_started_[session.id] = session.started;
            continue;
        }
        Page page;
        page.session = session;
        pages_.push_back(std::move(page));
        std::size_t index = pages_.size() - 1;
        if (terminal(session.state)) {
            new_terminal.push_back(index);
        } else {
            new_working.push_back(index);
        }
        existing_ids.push_back(session.id);
        left_started_.erase(session.id);
    }

    normalize_choice();
    if (!new_working.empty()) {
        bool stay = chosen_ && had_current && current_ == old_current && !pages_.empty() &&
                    pages_[current_].session.id == *chosen_ && !terminal(pages_[current_].session.state);
        if (stay) {
            for (std::size_t index : new_working) {
                pages_[index].pulse_until = now + 4;
            }
        } else {
            for (std::size_t i = 0; i + 1 < new_working.size(); ++i) {
                pages_[new_working[i]].pulse_until = now + 4;
            }
            std::size_t last = new_working.back();
            pages_[last].pulse_until.reset();
            if (had_current) {
                int direction = last > old_current ? 1 : -1;
                record_move(old_current_id, pages_[last].session.id, direction);
            }
            current_ = last;
            chosen_.reset();
        }
    } else if (!had_current && !new_terminal.empty() && pages_.size() == new_terminal.size()) {
        current_ = new_terminal.front();
        chosen_.reset();
    } else if (!had_current && !pages_.empty() && old_count == 0) {
        current_ = 0;
    }
    normalize_choice();
    remove_due(now);
}

void Pages::tick(double now) {
    advance_to(now);
    remove_due(now);
}

void Pages::set_watched(bool watched, double now) {
    advance_to(now);
    watched_ = watched;
    remove_due(now);
}

bool Pages::next(double now) {
    advance_to(now);
    remove_due(now);
    if (pages_.empty() || current_ + 1 >= pages_.size()) {
        return false;
    }
    std::size_t old = current_;
    current_ = old + 1;
    record_move(pages_[old].session.id, pages_[current_].session.id, 1);
    chosen_ = pages_[current_].session.id;
    normalize_choice();
    remove_due(now);
    return true;
}

bool Pages::previous(double now) {
    advance_to(now);
    remove_due(now);
    if (pages_.empty() || current_ == 0) {
        return false;
    }
    std::size_t old = current_;
    current_ = old - 1;
    record_move(pages_[old].session.id, pages_[current_].session.id, -1);
    chosen_ = pages_[current_].session.id;
    normalize_choice();
    remove_due(now);
    return true;
}

bool Pages::choose(std::size_t index, double now) {
    advance_to(now);
    remove_due(now);
    if (pages_.empty() || index >= pages_.size() || index == current_) {
        return false;
    }
    std::size_t old = current_;
    current_ = index;
    record_move(pages_[old].session.id, pages_[current_].session.id, index > old ? 1 : -1);
    chosen_ = pages_[current_].session.id;
    normalize_choice();
    remove_due(now);
    return true;
}

bool Pages::asleep() const {
    return pages_.empty();
}

std::size_t Pages::count() const {
    return pages_.size();
}

std::size_t Pages::current_index() const {
    return pages_.empty() ? 0 : current_;
}

const Session* Pages::current() const {
    if (pages_.empty() || current_ >= pages_.size()) {
        return nullptr;
    }
    return &pages_[current_].session;
}

std::vector<Session> Pages::sessions() const {
    std::vector<Session> result;
    for (const auto& page : pages_) {
        result.push_back(page.session);
    }
    return result;
}

std::vector<PageDot> Pages::dots(double now) const {
    std::vector<PageDot> result;
    for (std::size_t i = 0; i < pages_.size(); ++i) {
        PageDot dot;
        dot.state = dot_for(pages_[i].session.state);
        dot.current = i == current_;
        dot.pulsing = pages_[i].pulse_until && *pages_[i].pulse_until > now;
        result.push_back(dot);
    }
    return result;
}

std::optional<Move> Pages::take_move() {
    std::optional<Move> result = move_;
    move_.reset();
    return result;
}

std::optional<double> Pages::next_change(double now) const {
    std::optional<double> earliest;
    auto consider = [&](double when) {
        if (!earliest || when < *earliest) {
            earliest = when;
        }
    };
    if (!pages_.empty() && current_ < pages_.size()) {
        const Page& page = pages_[current_];
        if (terminal(page.session.state) && watched_) {
            double accumulated = page.watched_terminal;
            if (has_time_ && now > last_time_) {
                accumulated += now - last_time_;
            }
            double threshold = watched_limit(page.session.state);
            double remaining = threshold - accumulated;
            if (remaining <= 0) {
                consider(now);
            } else {
                consider(now + remaining);
            }
        }
    }
    for (std::size_t i = 0; i < pages_.size(); ++i) {
        const Page& page = pages_[i];
        if (i != current_) {
            const std::string& state = page.session.state;
            if (state == "done" || state == "stopped") {
                double expiry = page.session.ended + 60;
                consider(expiry >= now ? expiry : now);
            }
        }
        if (page.pulse_until && *page.pulse_until > now) {
            consider(*page.pulse_until);
        }
    }
    return earliest;
}

}
