#include "check.hpp"
#include "view/pages.hpp"

#include <string>
#include <utility>
#include <vector>

namespace {

pets::Session make_session(const std::string& id, const std::string& state, const std::string& project = "p",
                           double started = 0, double ended = 0) {
    pets::Session session;
    session.id = id;
    session.pet = "claude";
    session.project = project;
    session.state = state;
    session.started = started;
    session.ended = ended;
    return session;
}

std::vector<std::string> ids(const pets::view::Pages& pages) {
    std::vector<std::string> result;
    for (const auto& session : pages.sessions()) {
        result.push_back(session.id);
    }
    return result;
}

}

int main() {
    using namespace pets::view;
    using pets::Session;

    {
        Pages pages;
        std::vector<Session> sessions = {make_session("a", "working"), make_session("b", "working")};
        pages.update(sessions, 0);
        pages.update({make_session("c", "working"), make_session("b", "working"), make_session("a", "working")}, 1);
        CHECK(ids(pages) == (std::vector<std::string>{"a", "b", "c"}));
    }

    {
        for (auto [state, limit] : {std::pair<std::string, double>{"done", 6}, {"failed", 8}, {"stopped", 2}}) {
            Pages pages;
            pages.update({make_session("a", state, "p", 0, 0)}, 0);
            pages.set_watched(true, 0);
            pages.tick(limit - .1);
            CHECK(pages.count() == 1);
            pages.tick(limit);
            CHECK(pages.count() == 0);
        }
        Pages pages;
        pages.update({make_session("a", "done", "p", 0, 0)}, 0);
        pages.set_watched(true, 0);
        pages.tick(3);
        pages.set_watched(false, 3);
        pages.tick(10);
        CHECK(pages.count() == 1);
        pages.set_watched(true, 10);
        pages.tick(12.9);
        CHECK(pages.count() == 1);
        pages.tick(13.1);
        CHECK(pages.count() == 0);
    }

    {
        Pages pages;
        pages.update({make_session("a", "working")}, 0);
        pages.set_watched(true, 0);
        pages.tick(5);
        pages.update({make_session("a", "done", "p", 0, 5)}, 5);
        pages.tick(10.9);
        CHECK(pages.count() == 1);
        pages.tick(11.1);
        CHECK(pages.count() == 0);
    }

    {
        Pages pages;
        pages.update({make_session("a", "working"), make_session("b", "done", "p", 0, 100)}, 0);
        CHECK(pages.count() == 2);
        pages.tick(159);
        CHECK(pages.count() == 2);
        pages.tick(160);
        CHECK(pages.count() == 1);

        Pages failed;
        failed.update({make_session("a", "working"), make_session("f", "failed", "p", 0, 0)}, 0);
        failed.tick(1000);
        CHECK(failed.count() == 2);

        Pages stopped;
        stopped.update({make_session("a", "working"), make_session("s", "stopped", "p", 0, 50)}, 0);
        stopped.tick(109);
        CHECK(stopped.count() == 2);
        stopped.tick(110);
        CHECK(stopped.count() == 1);

        Pages current;
        current.update({make_session("a", "done", "p", 0, 0)}, 0);
        current.tick(1000);
        CHECK(current.count() == 1);
        CHECK(current.current() && current.current()->id == "a");
    }

    {
        Pages pages;
        pages.update({make_session("a", "working"), make_session("b", "working"), make_session("c", "working")}, 0);
        pages.choose(1, 0);
        pages.update({make_session("a", "working"), make_session("b", "done", "p", 0, 0), make_session("c", "working")},
                     0);
        pages.set_watched(true, 0);
        CHECK(pages.current() && pages.current()->id == "b");
        pages.tick(6);
        CHECK(pages.current() && pages.current()->id == "c");
        CHECK(pages.current_index() == 1);
        std::optional<Move> move = pages.take_move();
        CHECK(move && move->from == "b" && move->to == "c" && move->direction == 1);

        pages.set_watched(false, 6);
        pages.tick(7);
        pages.set_watched(true, 7);
        pages.update({make_session("a", "working"), make_session("c", "done", "p", 0, 7)}, 7);
        pages.tick(13);
        CHECK(pages.current() && pages.current()->id == "a");
        move = pages.take_move();
        CHECK(move && move->from == "c" && move->to == "a" && move->direction == -1);

        pages.update({make_session("a", "done", "p", 0, 13)}, 13);
        pages.tick(19);
        CHECK(pages.asleep());
        CHECK(pages.count() == 0);
        CHECK(!pages.current());
        CHECK(!pages.take_move().has_value());
    }

    {
        Pages pages;
        pages.update({make_session("a", "working")}, 0);
        pages.set_watched(true, 0);
        pages.update({make_session("a", "done", "p", 0, 0)}, 0);
        pages.tick(6);
        CHECK(pages.asleep());
        pages.update({make_session("a", "done", "p", 0, 0)}, 7);
        CHECK(pages.asleep());
        pages.update({make_session("a", "done", "p", 10, 10)}, 11);
        CHECK(pages.count() == 1);

        Pages working;
        working.update({make_session("x", "working"), make_session("y", "working")}, 0);
        working.choose(0, 0);
        working.update({make_session("x", "working"), make_session("y", "working")}, 0);
        working.choose(1, 0);
        working.update({make_session("x", "working"), make_session("y", "done", "p", 0, 0)}, 0);
        working.set_watched(true, 0);
        working.tick(6);
        CHECK(ids(working) == (std::vector<std::string>{"x"}));
        working.update({make_session("x", "working"), make_session("y", "done", "p", 0, 0)}, 7);
        CHECK(ids(working) == (std::vector<std::string>{"x"}));
        working.update({make_session("x", "working"), make_session("y", "waiting", "p", 0, 0)}, 7);
        CHECK(ids(working) == (std::vector<std::string>{"x", "y"}));
        working.update({make_session("x", "working"), make_session("y", "done", "p", 20, 20)}, 20);
        CHECK(ids(working) == (std::vector<std::string>{"x", "y"}));
    }

    {
        Pages pages;
        pages.update({make_session("a", "working")}, 0);
        pages.update({}, 1);
        CHECK(pages.count() == 0);

        Pages waiting;
        waiting.update({make_session("a", "waiting")}, 0);
        waiting.update({}, 1);
        CHECK(waiting.count() == 0);

        Pages terminal;
        terminal.update({make_session("a", "done", "p", 0, 0)}, 0);
        terminal.set_watched(true, 0);
        terminal.update({}, 3);
        CHECK(terminal.count() == 1);
        terminal.tick(6);
        CHECK(terminal.count() == 0);

        Pages noncurrent;
        noncurrent.update({make_session("a", "working"), make_session("b", "done", "p", 0, 100)}, 0);
        noncurrent.update({make_session("a", "working")}, 120);
        CHECK(ids(noncurrent) == (std::vector<std::string>{"a", "b"}));
        noncurrent.tick(160);
        CHECK(ids(noncurrent) == (std::vector<std::string>{"a"}));
    }

    {
        Pages pages;
        pages.update({make_session("old-done", "done", "p", 0, 89), make_session("old-stop", "stopped", "p", 0, 89),
                      make_session("recent", "done", "p", 0, 95), make_session("failed", "failed", "p", 0, 0),
                      make_session("work", "working")},
                     100);
        CHECK(ids(pages) == (std::vector<std::string>{"recent", "failed", "work"}));

        Pages later;
        later.update({make_session("recent", "done", "p", 0, 995)}, 1000);
        CHECK(later.count() == 1);
    }

    {
        Pages pages;
        pages.update({make_session("a", "working")}, 0);
        CHECK(pages.current() && pages.current()->id == "a");
        pages.update({make_session("a", "working"), make_session("b", "working")}, 1);
        CHECK(pages.current() && pages.current()->id == "b");
        std::optional<Move> move = pages.take_move();
        CHECK(move && move->from == "a" && move->to == "b" && move->direction == 1);

        Pages chosen;
        chosen.update({make_session("a", "working"), make_session("b", "working")}, 0);
        CHECK(chosen.current() && chosen.current()->id == "b");
        CHECK(chosen.previous(0));
        CHECK(chosen.current() && chosen.current()->id == "a");
        chosen.take_move();
        chosen.update({make_session("a", "working"), make_session("b", "working"), make_session("c", "waiting")}, 1);
        CHECK(chosen.current() && chosen.current()->id == "a");
        CHECK(!chosen.take_move().has_value());
        std::vector<PageDot> dots = chosen.dots(1);
        CHECK(dots.size() == 3);
        CHECK(dots[0].current);
        CHECK(dots[2].state == Dot::Waiting && dots[2].pulsing && !dots[2].current);
        CHECK(!chosen.dots(5)[0].pulsing);
        CHECK(!chosen.dots(5)[2].pulsing);

        Pages many;
        many.update({make_session("a", "working")}, 0);
        many.update({make_session("a", "working"), make_session("b", "working"), make_session("c", "working")}, 1);
        CHECK(many.current() && many.current()->id == "c");
        dots = many.dots(1);
        CHECK(dots.size() == 3);
        CHECK(dots[1].pulsing && !dots[1].current);
        CHECK(dots[2].current && !dots[2].pulsing);
    }

    {
        Pages pages;
        pages.update({make_session("a", "working"), make_session("b", "working")}, 0);
        pages.choose(0, 0);
        pages.update({make_session("a", "done", "p", 0, 0), make_session("b", "working"), make_session("c", "working")},
                     1);
        CHECK(pages.current() && pages.current()->id == "c");
        CHECK(ids(pages) == (std::vector<std::string>{"a", "b", "c"}));
    }

    {
        Pages pages;
        pages.update({make_session("a", "working")}, 0);
        pages.update({make_session("a", "working"), make_session("d", "done", "p", 0, 0)}, 1);
        CHECK(pages.current() && pages.current()->id == "a");
        CHECK(pages.count() == 2);
        std::vector<PageDot> dots = pages.dots(1);
        CHECK(dots[1].state == Dot::Done && !dots[1].current);
        CHECK(!pages.take_move().has_value());
        pages.update({make_session("a", "working"), make_session("d", "done", "p", 0, 0),
                      make_session("f", "failed", "p", 0, 0)},
                     2);
        CHECK(pages.current() && pages.current()->id == "a");
        CHECK(pages.dots(2)[2].state == Dot::Failed);
    }

    {
        Pages pages;
        pages.update({make_session("a", "working"), make_session("b", "working"), make_session("c", "working")}, 0);
        CHECK(pages.current() && pages.current()->id == "c");
        CHECK(pages.current_index() == 2);
        pages.take_move();
        CHECK(!pages.next(0));
        CHECK(pages.current() && pages.current()->id == "c");
        CHECK(!pages.take_move().has_value());
        CHECK(!pages.choose(5, 0));
        CHECK(pages.current() && pages.current()->id == "c");
        CHECK(!pages.take_move().has_value());
        CHECK(!pages.choose(2, 0));
        CHECK(pages.current() && pages.current()->id == "c");
        CHECK(!pages.take_move().has_value());
        CHECK(pages.choose(1, 0));
        CHECK(pages.current() && pages.current()->id == "b");
        std::optional<Move> move = pages.take_move();
        CHECK(move && move->from == "c" && move->to == "b" && move->direction == -1);
        CHECK(pages.previous(0));
        CHECK(pages.current() && pages.current()->id == "a");
        CHECK(!pages.previous(0));
        CHECK(pages.current() && pages.current()->id == "a");
    }

    {
        Pages pages;
        pages.update({make_session("a", "working")}, 0);
        CHECK(!pages.take_move().has_value());
        pages.update({make_session("a", "working"), make_session("b", "working"), make_session("c", "working")}, 1);
        pages.take_move();
        CHECK(pages.choose(0, 1));
        CHECK(pages.next(1));
        std::optional<Move> move = pages.take_move();
        CHECK(move && move->from == "a" && move->to == "b" && move->direction == 1);
        CHECK(!pages.take_move().has_value());
        CHECK(pages.previous(1));
        CHECK(pages.choose(2, 1));
        move = pages.take_move();
        CHECK(move && move->from == "a" && move->to == "c" && move->direction == 1);
    }

    {
        Pages pages;
        pages.update({make_session("a", "done", "p", 0, 0)}, 0);
        pages.set_watched(true, 0);
        std::optional<double> change = pages.next_change(0);
        CHECK(change && *change == 6);
        pages.set_watched(false, 0);
        CHECK(!pages.next_change(0).has_value());
        pages.set_watched(true, 0);
        pages.tick(3);
        CHECK(pages.next_change(3) && *pages.next_change(3) == 6);

        Pages expiry;
        expiry.update({make_session("a", "working"), make_session("b", "done", "p", 0, 0)}, 0);
        change = expiry.next_change(0);
        CHECK(change && *change == 60);
        expiry.tick(60);
        CHECK(ids(expiry) == (std::vector<std::string>{"a"}));

        Pages pulse;
        pulse.update({make_session("a", "working"), make_session("b", "working")}, 0);
        CHECK(pulse.previous(0));
        pulse.update({make_session("a", "working"), make_session("b", "working"), make_session("c", "working")}, 10);
        change = pulse.next_change(10);
        CHECK(change && *change == 14);
        pulse.tick(14);
        CHECK(!pulse.next_change(14).has_value());
        CHECK(!pulse.dots(14)[2].pulsing);
    }

    {
        Pages pages;
        pages.update({make_session("a", "working"), make_session("b", "working"), make_session("c", "working")}, 0);
        pages.set_watched(true, 0);
        pages.update({make_session("a", "done", "p", 0, 0), make_session("b", "done", "p", 0, 0),
                      make_session("c", "done", "p", 0, 0)},
                     0);
        CHECK(pages.current() && pages.current()->id == "c");
        pages.tick(6);
        CHECK(pages.current() && pages.current()->id == "b");
        pages.tick(12);
        CHECK(pages.current() && pages.current()->id == "a");
        pages.tick(18);
        CHECK(pages.asleep());
    }

    {
        Pages pages;
        pages.update({make_session("a", "working"), make_session("b", "working")}, 0);
        pages.update({make_session("a", "working"), make_session("b", "done", "p", 0, 0)}, 0);
        pages.set_watched(true, 0);
        pages.tick(3);
        CHECK(pages.previous(0));
        CHECK(pages.current() && pages.current()->id == "a");
        pages.tick(10);
        CHECK(pages.count() == 2);
        CHECK(pages.next(10));
        CHECK(pages.current() && pages.current()->id == "b");
        pages.tick(12.9);
        CHECK(pages.count() == 2);
        pages.tick(13.1);
        CHECK(ids(pages) == (std::vector<std::string>{"a"}));
    }

    {
        Pages pages;
        pages.update({make_session("x", "working"), make_session("y", "working")}, 0);
        pages.choose(1, 0);
        pages.update({make_session("x", "working"), make_session("y", "done", "p", 0, 0)}, 0);
        pages.set_watched(true, 0);
        pages.tick(6);
        CHECK(ids(pages) == (std::vector<std::string>{"x"}));
        pages.update({make_session("x", "working"), make_session("y", "working", "p", 7, 7)}, 7);
        CHECK(ids(pages) == (std::vector<std::string>{"x", "y"}));
        CHECK(pages.current() && pages.current()->id == "y");
    }

    {
        Pages pages;
        std::vector<Session> nine;
        for (int i = 0; i < 9; ++i) {
            nine.push_back(make_session("s" + std::to_string(i), "working"));
        }
        pages.update(nine, 0);
        CHECK(pages.count() == 9);
        CHECK(ids(pages).size() == 9);
        CHECK(pages.sessions().front().id == "s0");
        CHECK(pages.sessions().back().id == "s8");
        CHECK(pages.current() && pages.current()->id == "s8");
        CHECK(pages.dots(0).size() == 9);
    }

    {
        Pages pages;
        CHECK(pages.asleep());
        CHECK(pages.count() == 0);
        CHECK(pages.current_index() == 0);
        CHECK(!pages.current());
        CHECK(pages.sessions().empty());
        CHECK(pages.dots(0).empty());
        CHECK(!pages.next(0));
        CHECK(!pages.previous(0));
        CHECK(!pages.choose(0, 0));
        CHECK(!pages.next_change(0).has_value());
        CHECK(!pages.take_move().has_value());
    }

    {
        Pages pages;
        pages.update({make_session("a", "done", "p", 0, 0)}, 0);
        pages.tick(100);
        CHECK(pages.count() == 1);
        CHECK(pages.current() && pages.current()->id == "a");
        CHECK(!pages.next_change(100).has_value());
    }

    {
        Pages pages;
        pages.update({make_session("a", "working"), make_session("b", "working"), make_session("c", "working")}, 0);
        pages.take_move();
        CHECK(pages.previous(0));
        CHECK(pages.next(0));
        std::optional<Move> move = pages.take_move();
        CHECK(move && move->from == "b" && move->to == "c" && move->direction == 1);
        pages.take_move();
        CHECK(pages.previous(0));
        CHECK(pages.previous(0));
        move = pages.take_move();
        CHECK(move && move->from == "b" && move->to == "a" && move->direction == -1);
    }

    return check_failures ? 1 : 0;
}
