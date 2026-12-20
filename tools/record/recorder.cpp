#include "scene/scene.hpp"
#include "view/demo_script.hpp"
#include "window/layout.hpp"
#include "window/pet_window.hpp"

#include "core/session.hpp"

#include <QApplication>
#include <QByteArray>
#include <QColor>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEnterEvent>
#include <QEvent>
#include <QEventLoop>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QRegion>
#include <QSizeF>
#include <QString>
#include <QTimer>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <condition_variable>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <unistd.h>

using namespace pets::window;
namespace scene = pets::scene;
namespace view = pets::view;

namespace {

constexpr double kFrameSeconds = 0.08;
constexpr int kFrameMilliseconds = 80;
constexpr double kSpritesDpr = 1.0;

struct CanvasSpec {
    int width;
    int height;
};

class FrameWriter {
public:
    FrameWriter()
        : worker_([this] { write_loop(); }) {
    }

    ~FrameWriter() {
        finish();
    }

    FrameWriter(const FrameWriter&) = delete;
    FrameWriter& operator=(const FrameWriter&) = delete;

    void add(QByteArray bytes) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            queue_.push_back(std::move(bytes));
        }
        ready_.notify_one();
    }

    bool failed() const {
        return failed_.load();
    }

    bool finish() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            done_ = true;
        }
        ready_.notify_all();
        if (worker_.joinable()) {
            worker_.join();
        }
        return !failed_.load();
    }

private:
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<QByteArray> queue_;
    bool done_ = false;
    std::atomic<bool> failed_{false};
    std::thread worker_;

    void write_loop() {
        while (true) {
            QByteArray bytes;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                ready_.wait(lock, [this] { return done_ || !queue_.empty(); });
                if (queue_.empty() && done_) {
                    return;
                }
                bytes = std::move(queue_.front());
                queue_.pop_front();
            }
            const char* data = bytes.constData();
            qsizetype remaining = bytes.size();
            while (remaining > 0) {
                ssize_t written = ::write(STDOUT_FILENO, data, static_cast<std::size_t>(remaining));
                if (written < 0) {
                    if (errno == EINTR) {
                        continue;
                    }
                    failed_.store(true);
                    return;
                }
                data += written;
                remaining -= written;
            }
        }
    }
};

QImage render_window(PetWindow& window, double dpr) {
    QImage image(qRound(window.width() * dpr), qRound(window.height() * dpr), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(dpr);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    window.render(&painter, QPoint(0, 0), QRegion(),
                  QWidget::RenderFlags(QWidget::DrawWindowBackground | QWidget::DrawChildren));
    return image;
}

void draw_window(QPainter& painter, const QImage& image, QPointF top_left, int width, int height, int corner) {
    painter.save();
    painter.setPen(Qt::NoPen);
    for (int layer = 7; layer >= 1; --layer) {
        double spread = layer * 0.8;
        QRectF rect(top_left.x() - spread, top_left.y() - spread + 5.0, width + 2 * spread, height + 2 * spread);
        painter.setBrush(QColor(15, 22, 32, 12));
        painter.drawRoundedRect(rect, corner + spread, corner + spread);
    }
    painter.drawImage(QRectF(top_left, QSizeF(width, height)), image);
    painter.restore();
}

QFont caption_font(bool mono) {
    QFont font = QFontDatabase::systemFont(mono ? QFontDatabase::FixedFont : QFontDatabase::GeneralFont);
    font.setPixelSize(mono ? 15 : 14);
    font.setWeight(QFont::Medium);
    return font;
}

void draw_caption(QPainter& painter, const QString& text, QPointF top_left, bool mono) {
    QFont font = caption_font(mono);
    QFontMetricsF metrics(font);
    double width = metrics.horizontalAdvance(text) + 22.0;
    double height = metrics.height() + 12.0;
    QRectF box(top_left, QSizeF(width, height));
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#20262e"));
    painter.drawRoundedRect(box, 6, 6);
    painter.setFont(font);
    painter.setPen(QColor("#f1f4f8"));
    painter.drawText(box.adjusted(11, 0, -11, 0), Qt::AlignLeft | Qt::AlignVCenter, text);
    painter.restore();
}

void draw_pointer(QPainter& painter, QPointF tip) {
    QPolygonF arrow;
    arrow << QPointF(0, 0) << QPointF(0, 17) << QPointF(4.3, 13.3) << QPointF(7.5, 20.0) << QPointF(10.2, 18.8)
          << QPointF(7.1, 12.2) << QPointF(12.5, 12.2);
    arrow.translate(tip);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    QPolygonF shadow = arrow;
    shadow.translate(1.2, 1.8);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 55));
    painter.drawPolygon(shadow);
    painter.setPen(QPen(Qt::white, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(QColor("#1f242b"));
    painter.drawPolygon(arrow);
    painter.restore();
}

struct Ripple {
    QPointF at;
    double start;
};

void draw_ripples(QPainter& painter, const std::vector<Ripple>& ripples, double now) {
    painter.save();
    for (const Ripple& ripple : ripples) {
        double age = now - ripple.start;
        if (age < 0 || age > 0.5) {
            continue;
        }
        double progress = age / 0.5;
        double radius = 6.0 + 22.0 * progress;
        int alpha = static_cast<int>(190.0 * (1.0 - progress) * (1.0 - progress));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(31, 111, 235, alpha), 2.5));
        painter.drawEllipse(ripple.at, radius, radius);
        if (progress < 0.55) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(31, 111, 235, alpha / 4));
            painter.drawEllipse(ripple.at, 5, 5);
        }
    }
    painter.restore();
}

void write_frame(FrameWriter& writer, const QImage& frame) {
    QImage rgba = frame.convertToFormat(QImage::Format_RGBA8888);
    writer.add(QByteArray(reinterpret_cast<const char*>(rgba.constBits()), static_cast<qsizetype>(rgba.sizeInBytes())));
}

template <typename Advance, typename Render> int run_recording(double duration, Advance advance, Render render) {
    const int total_frames = static_cast<int>(std::lround(duration / kFrameSeconds));
    FrameWriter writer;
    QElapsedTimer clock;
    QTimer timer;
    int last_frame = 0;
    timer.setTimerType(Qt::PreciseTimer);
    timer.setInterval(kFrameMilliseconds);
    clock.start();
    advance(0.0);
    write_frame(writer, render(0.0));
    QObject::connect(&timer, &QTimer::timeout, [&] {
        if (writer.failed()) {
            timer.stop();
            QCoreApplication::exit(1);
            return;
        }
        double elapsed = static_cast<double>(clock.elapsed()) / 1000.0;
        int frame_index = static_cast<int>(std::floor(elapsed / kFrameSeconds));
        if (frame_index >= total_frames) {
            frame_index = total_frames - 1;
        }
        if (frame_index <= last_frame) {
            return;
        }
        double scene_time = std::min(elapsed, duration - 0.0001);
        advance(scene_time);
        QImage rgba = render(scene_time).convertToFormat(QImage::Format_RGBA8888);
        QByteArray bytes(reinterpret_cast<const char*>(rgba.constBits()), static_cast<qsizetype>(rgba.sizeInBytes()));
        for (int index = last_frame + 1; index <= frame_index; ++index) {
            writer.add(bytes);
        }
        last_frame = frame_index;
        if (last_frame >= total_frames - 1) {
            timer.stop();
            QCoreApplication::exit(0);
        }
    });
    timer.start();
    int code = QCoreApplication::exec();
    if (!writer.finish()) {
        return 1;
    }
    return code;
}

void paint_desktop(QImage& image) {
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(QRectF(0, 0, 960, 600), QColor("#a5cce8"));
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#ffe39a"));
    painter.drawEllipse(QPointF(775, 118), 56, 56);

    QPainterPath far_hills;
    far_hills.moveTo(0, 382);
    far_hills.cubicTo(160, 303, 310, 322, 470, 370);
    far_hills.cubicTo(620, 414, 760, 312, 960, 352);
    far_hills.lineTo(960, 600);
    far_hills.lineTo(0, 600);
    far_hills.closeSubpath();
    painter.fillPath(far_hills, QColor("#b4d4bd"));

    QPainterPath mid_hills;
    mid_hills.moveTo(0, 430);
    mid_hills.cubicTo(170, 380, 320, 404, 480, 444);
    mid_hills.cubicTo(650, 486, 790, 402, 960, 426);
    mid_hills.lineTo(960, 600);
    mid_hills.lineTo(0, 600);
    mid_hills.closeSubpath();
    painter.fillPath(mid_hills, QColor("#86b691"));

    QPainterPath near_hills;
    near_hills.moveTo(0, 492);
    near_hills.cubicTo(200, 456, 360, 470, 540, 505);
    near_hills.cubicTo(700, 536, 830, 482, 960, 500);
    near_hills.lineTo(960, 600);
    near_hills.lineTo(0, 600);
    near_hills.closeSubpath();
    painter.fillPath(near_hills, QColor("#5f9a78"));

    QRectF editor(64, 78, 440, 226);
    QPainterPath editor_path;
    editor_path.addRoundedRect(editor, 8, 8);
    painter.save();
    painter.setClipPath(editor_path);
    painter.fillRect(editor, QColor("#f5f7fa"));
    painter.fillRect(QRectF(64, 78, 440, 24), QColor("#dce4ee"));
    painter.fillRect(QRectF(64, 102, 88, 202), QColor("#e9eef4"));
    painter.restore();

    painter.setBrush(QColor("#c7d0dc"));
    painter.drawEllipse(QPointF(78, 90), 4, 4);
    painter.drawEllipse(QPointF(92, 90), 4, 4);
    painter.drawEllipse(QPointF(106, 90), 4, 4);

    for (int row = 0; row < 8; ++row) {
        double y = 116 + row * 16;
        double width = row % 3 == 0 ? 44 : row % 3 == 1 ? 56 : 36;
        painter.setBrush(QColor("#cbd5e1"));
        painter.drawRoundedRect(QRectF(72, y, width, 6), 3, 3);
    }

    static const char* const kBarColors[] = {"#5c8dbc", "#9a7fbe", "#62a878", "#d49a5f", "#8892a0"};
    for (int row = 0; row < 10; ++row) {
        double y = 116 + row * 16;
        double x = 166 + (row % 4 == 1 ? 18 : row % 4 == 2 ? 36 : 0);
        const int pieces = 3 + (row % 2);
        for (int piece = 0; piece < pieces; ++piece) {
            double width = 28 + ((row * 13 + piece * 29) % 74);
            if (x + width > 492) {
                width = 492 - x;
            }
            if (width <= 4) {
                break;
            }
            painter.setBrush(QColor(kBarColors[(row + piece * 2) % 5]));
            painter.drawRoundedRect(QRectF(x, y, width, 7), 2, 2);
            x += width + 8;
        }
    }

    painter.fillRect(QRectF(0, 0, 960, 28), QColor("#273142"));
    QFont clock_font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    clock_font.setPixelSize(14);
    clock_font.setWeight(QFont::Medium);
    painter.setFont(clock_font);
    painter.setPen(QColor("#eef2f7"));
    painter.drawText(QRectF(0, 0, 938, 28), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("09:41"));
    painter.end();
}

double ease_out(double value) {
    double inverse = 1.0 - value;
    return 1.0 - inverse * inverse * inverse;
}

QPointF mix(QPointF from, QPointF to, double progress) {
    return from + (to - from) * progress;
}

void feed_demo_frame(PetWindow& window, bool crab, double time) {
    view::DemoFrame frame = view::demo_frame(time);
    window.set_sessions(crab ? frame.claude : frame.cmd, time);
}

int run_demo(bool crab) {
    CanvasSpec spec{368, 312};
    PetWindow window(crab ? scene::Kind::Crab : scene::Kind::Whale, true, 100, layout_for(100).width);
    feed_demo_frame(window, crab, 0.0);
    window.show();
    double demo_time = 0.0;
    double next_update = 0.2;
    auto advance = [&](double elapsed) {
        while (next_update <= elapsed + 1e-9 && demo_time < 49.8) {
            demo_time += 0.2;
            feed_demo_frame(window, crab, demo_time);
            next_update += 0.2;
        }
    };
    auto render = [&](double) {
        QImage frame(spec.width, spec.height, QImage::Format_ARGB32_Premultiplied);
        frame.fill(QColor("#e8edf2"));
        QPainter painter(&frame);
        painter.setRenderHint(QPainter::Antialiasing);
        QImage image = render_window(window, kSpritesDpr);
        draw_window(painter, image, QPointF(24, 24), window.width(), window.height(), layout_for(100).corner);
        painter.end();
        return frame;
    };
    return run_recording(50.0, advance, render);
}

QString size_caption(double elapsed) {
    if (elapsed < 3.0) {
        return QStringLiteral("cortex-pets size 100");
    }
    if (elapsed < 6.0) {
        return QStringLiteral("cortex-pets size 75");
    }
    if (elapsed < 9.0) {
        return QStringLiteral("cortex-pets size 50");
    }
    if (elapsed < 12.0) {
        return QStringLiteral("cortex-pets size 100");
    }
    if (elapsed < 15.0) {
        return QStringLiteral("cortex-pets size cmd 50");
    }
    return QStringLiteral("cortex-pets size cmd 100");
}

int run_sizes() {
    CanvasSpec spec{960, 600};
    QImage desktop(spec.width, spec.height, QImage::Format_ARGB32_Premultiplied);
    paint_desktop(desktop);
    PetWindow crab(scene::Kind::Crab, true, 100, layout_for(100).width);
    PetWindow whale(scene::Kind::Whale, true, 100, layout_for(100).width);
    view::DemoFrame first = view::demo_frame(0.0);
    crab.set_sessions(first.claude, 0.0);
    whale.set_sessions(first.cmd, 0.0);
    crab.move(279, 311);
    whale.move(615, 311);
    crab.show();
    whale.show();
    int crab_percent = 100;
    int whale_percent = 100;
    double demo_time = 0.0;
    double next_update = 0.2;
    bool at75 = false;
    bool at50 = false;
    bool at100 = false;
    bool whale50 = false;
    bool whale100 = false;
    auto advance = [&](double elapsed) {
        if (!at75 && elapsed >= 3.0) {
            crab.set_size(75);
            whale.set_size(75);
            crab_percent = 75;
            whale_percent = 75;
            at75 = true;
        }
        if (!at50 && elapsed >= 6.0) {
            crab.set_size(50);
            whale.set_size(50);
            crab_percent = 50;
            whale_percent = 50;
            at50 = true;
        }
        if (!at100 && elapsed >= 9.0) {
            crab.set_size(100);
            whale.set_size(100);
            crab_percent = 100;
            whale_percent = 100;
            at100 = true;
        }
        if (!whale50 && elapsed >= 12.0) {
            whale.set_size(50);
            whale_percent = 50;
            whale50 = true;
        }
        if (!whale100 && elapsed >= 15.0) {
            whale.set_size(100);
            whale_percent = 100;
            whale100 = true;
        }
        while (next_update <= elapsed + 1e-9 && demo_time < 49.8) {
            demo_time += 0.2;
            view::DemoFrame frame = view::demo_frame(demo_time);
            crab.set_sessions(frame.claude, demo_time);
            whale.set_sessions(frame.cmd, demo_time);
            next_update += 0.2;
        }
    };
    auto render = [&](double elapsed) {
        QImage frame = desktop.copy();
        QPainter painter(&frame);
        painter.setRenderHint(QPainter::Antialiasing);
        QImage crab_image = render_window(crab, kSpritesDpr);
        draw_window(painter, crab_image, QPointF(crab.pos()), crab.width(), crab.height(),
                    layout_for(crab_percent).corner);
        QImage whale_image = render_window(whale, kSpritesDpr);
        draw_window(painter, whale_image, QPointF(whale.pos()), whale.width(), whale.height(),
                    layout_for(whale_percent).corner);
        draw_caption(painter, size_caption(elapsed), QPointF(24, 542), true);
        painter.end();
        return frame;
    };
    return run_recording(18.0, advance, render);
}

QPointF click_point(const scene::Creature& creature, const Layout& layout) {
    return QPointF(creature.at().x * layout.scene_scale, creature.middle() * layout.scene_scale);
}

void send_click(PetWindow& window, QPointF local) {
    QPointF global = QPointF(window.mapToGlobal(local.toPoint()));
    QMouseEvent press(QEvent::MouseButtonPress, local, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, local, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &release);
}

void send_press(PetWindow& window, QPointF local, QPointF global) {
    QMouseEvent press(QEvent::MouseButtonPress, local, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &press);
}

void send_move(PetWindow& window, QPointF local, QPointF global) {
    QMouseEvent move(QEvent::MouseMove, local, global, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &move);
}

void send_release(PetWindow& window, QPointF local, QPointF global) {
    QMouseEvent release(QEvent::MouseButtonRelease, local, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&window, &release);
}

void send_enter(PetWindow& window, QPointF local) {
    QPointF global = QPointF(window.mapToGlobal(local.toPoint()));
    QEnterEvent event(local, local, global);
    QApplication::sendEvent(&window, &event);
}

void send_leave(PetWindow& window) {
    QEvent event(QEvent::Leave);
    QApplication::sendEvent(&window, &event);
}

struct ClicksDirector {
    static constexpr double kSegStart[15] = {0.0,  1.28,  4.16,  4.80,  6.24,  6.80,  8.00, 8.56,
                                             9.76, 10.24, 10.96, 11.28, 12.00, 12.32, 12.80};
    static constexpr double kSegEnd[15] = {1.28,  4.16,  4.80,  6.24,  6.80,  8.00,  8.56, 9.76,
                                           10.24, 10.96, 11.28, 12.00, 12.32, 12.80, 14.00};

    PetWindow& window;
    const Layout& layout = layout_for(100);
    QPointF original_pos;
    QPointF pointer{24, 408};
    QPointF move_start;
    QPointF drag_local{160, 200};
    QPointF drag_delta{120, -40};
    int segment = -1;
    bool inside = false;
    bool dragging = false;
    bool click1 = false;
    bool click2 = false;
    bool click_baby = false;
    bool click_next = false;
    bool click_dot = false;
    bool press1 = false;
    bool release1 = false;
    bool press2 = false;
    bool release2 = false;
    bool click_minus = false;
    const scene::Creature* baby = nullptr;
    std::vector<Ripple> ripples;
    double last_time = 0.0;
    double now = 0.0;

    explicit ClicksDirector(PetWindow& widget)
        : window(widget),
          original_pos(QPointF(widget.pos())) {
    }

    QPointF canvas_local(QPointF local) const {
        return QPointF(window.pos()) + local;
    }

    int segment_for(double time) const {
        for (int index = 0; index < 15; ++index) {
            if (time < kSegEnd[index]) {
                return index;
            }
        }
        return 14;
    }

    const scene::Creature* valid_baby() const {
        const scene::Scene& current = window.current_scene();
        std::vector<const scene::Creature*> order = current.by_depth();
        std::stable_sort(order.begin(), order.end(),
                         [](const scene::Creature* a, const scene::Creature* b) { return a->depth() > b->depth(); });
        const scene::Creature* fallback = nullptr;
        for (const scene::Creature* candidate : order) {
            if (candidate == &current.main() || candidate->leaving()) {
                continue;
            }
            if (!fallback) {
                fallback = candidate;
            }
            scene::Point at{candidate->at().x, candidate->middle()};
            const scene::Creature* hit = nullptr;
            for (const scene::Creature* other : order) {
                double distance = std::hypot(at.x - other->at().x, at.y - other->middle());
                if (distance < 46.0 * other->scale()) {
                    hit = other;
                    break;
                }
            }
            if (hit == candidate) {
                return candidate;
            }
        }
        return fallback;
    }

    QPointF main_target() const {
        return canvas_local(click_point(window.current_scene().main(), layout));
    }

    QPointF baby_target() const {
        if (baby && !baby->leaving()) {
            return canvas_local(click_point(*baby, layout));
        }
        return main_target();
    }

    QPointF next_target() const {
        return canvas_local(QPointF(layout.width - layout.arrow_inset, layout.arrow_y));
    }

    QPointF dot_target() const {
        return canvas_local(dot_rect(layout, 0, 3).center());
    }

    QPointF minus_target() const {
        return canvas_local(QPointF(layout.width - layout.minimize_inset, layout.button_y));
    }

    QPointF drag_canvas_from(QPointF window_pos) const {
        return window_pos + drag_local;
    }

    void add_ripple(QPointF at, double time) {
        ripples.push_back({at, time});
    }

    void prune_ripples(double time) {
        ripples.erase(std::remove_if(ripples.begin(), ripples.end(),
                                     [time](const Ripple& ripple) { return time - ripple.start > 0.5; }),
                      ripples.end());
    }

    void do_click_main(double time) {
        QPointF local = click_point(window.current_scene().main(), layout);
        pointer = canvas_local(local);
        send_click(window, local);
        add_ripple(pointer, time);
    }

    void do_click_baby(double time) {
        if (!baby || baby->leaving()) {
            baby = valid_baby();
        }
        QPointF local = baby ? click_point(*baby, layout) : click_point(window.current_scene().main(), layout);
        pointer = canvas_local(local);
        send_click(window, local);
        add_ripple(pointer, time);
    }

    void do_press(QPointF local, QPointF global) {
        pointer = global;
        send_press(window, local, global);
        dragging = true;
    }

    void do_final_move_and_release(QPointF local, QPointF global) {
        pointer = global;
        send_move(window, local, global);
        send_release(window, local, global);
        dragging = false;
    }

    void advance(double time) {
        now = time;
        int next_segment = segment_for(time);
        if (next_segment != segment) {
            if (next_segment == 2) {
                baby = valid_baby();
            }
            move_start = pointer;
            segment = next_segment;
        }
        double start = kSegStart[segment];
        double end = kSegEnd[segment];
        double progress = end > start ? std::clamp((time - start) / (end - start), 0.0, 1.0) : 1.0;
        double eased = ease_out(progress);
        QPointF new_window_pos = original_pos + drag_delta;
        QPointF original_drag = drag_canvas_from(original_pos);
        QPointF new_drag = drag_canvas_from(new_window_pos);
        switch (segment) {
        case 0:
            pointer = mix(move_start, main_target(), eased);
            break;
        case 1:
            pointer = main_target();
            break;
        case 2:
            pointer = mix(move_start, baby_target(), eased);
            break;
        case 3:
            pointer = baby_target();
            break;
        case 4:
            pointer = mix(move_start, next_target(), eased);
            break;
        case 5:
            pointer = next_target();
            break;
        case 6:
            pointer = mix(move_start, dot_target(), eased);
            break;
        case 7:
            pointer = dot_target();
            break;
        case 8:
            pointer = mix(move_start, canvas_local(drag_local), eased);
            break;
        case 9:
            pointer = mix(move_start, new_drag, eased);
            break;
        case 10:
            pointer = new_drag;
            break;
        case 11:
            pointer = mix(move_start, original_drag, eased);
            break;
        case 12:
            pointer = original_drag;
            break;
        case 13:
            pointer = mix(move_start, minus_target(), eased);
            break;
        default:
            pointer = minus_target();
            break;
        }

        if (last_time < 1.28 && time >= 1.28 && !click1) {
            click1 = true;
            do_click_main(time);
        }
        if (last_time < 2.72 && time >= 2.72 && !click2) {
            click2 = true;
            do_click_main(time);
        }
        if (last_time < 4.80 && time >= 4.80 && !click_baby) {
            click_baby = true;
            do_click_baby(time);
        }
        if (last_time < 6.80 && time >= 6.80 && !click_next) {
            click_next = true;
            pointer = next_target();
            send_click(window, QPointF(layout.width - layout.arrow_inset, layout.arrow_y));
            add_ripple(pointer, time);
        }
        if (last_time < 8.56 && time >= 8.56 && !click_dot) {
            click_dot = true;
            pointer = dot_target();
            send_click(window, dot_rect(layout, 0, 3).center());
            add_ripple(pointer, time);
        }
        if (last_time < 10.24 && time >= 10.24 && !press1) {
            press1 = true;
            QPointF global = canvas_local(drag_local);
            do_press(drag_local, global);
            move_start = pointer;
        }
        if (last_time < 10.96 && time >= 10.96 && !release1) {
            release1 = true;
            do_final_move_and_release(drag_local, new_drag);
            move_start = pointer;
        }
        if (last_time < 11.28 && time >= 11.28 && !press2) {
            press2 = true;
            QPointF global = canvas_local(drag_local);
            do_press(drag_local, global);
            move_start = pointer;
        }
        if (last_time < 12.00 && time >= 12.00 && !release2) {
            release2 = true;
            do_final_move_and_release(drag_local, original_drag);
            move_start = pointer;
        }
        if (last_time < 12.80 && time >= 12.80 && !click_minus) {
            click_minus = true;
            pointer = minus_target();
            send_click(window, QPointF(layout.width - layout.minimize_inset, layout.button_y));
            add_ripple(pointer, time);
        }

        if (dragging && (segment == 9 || segment == 11)) {
            QPointF local = pointer - QPointF(window.pos());
            send_move(window, local, pointer);
        }

        bool now_inside = window.isVisible() &&
                          QRectF(QPointF(window.pos()), QSizeF(window.width(), window.height())).contains(pointer);
        if (now_inside && !inside) {
            QPointF local = pointer - QPointF(window.pos());
            send_enter(window, local);
        } else if (!now_inside && inside) {
            send_leave(window);
        }
        inside = now_inside;
        prune_ripples(time);
        last_time = time;
    }

    QImage render(double time) {
        QImage frame(640, 440, QImage::Format_ARGB32_Premultiplied);
        frame.fill(QColor("#e6ecf1"));
        QPainter painter(&frame);
        painter.setRenderHint(QPainter::Antialiasing);
        if (window.isVisible()) {
            QImage image = render_window(window, kSpritesDpr);
            draw_window(painter, image, QPointF(window.pos()), window.width(), window.height(), layout_for(100).corner);
        }
        draw_ripples(painter, ripples, time);
        draw_pointer(painter, pointer);
        draw_caption(painter, current_caption(time), QPointF(14, 14), false);
        painter.end();
        return frame;
    }

    QString current_caption(double time) const {
        if (time < 1.28) {
            return QStringLiteral("Move the pointer over the pet");
        }
        if (time < 2.72) {
            return QStringLiteral("Click the pet");
        }
        if (time < 4.16) {
            return QStringLiteral("Click it again");
        }
        if (time < 6.24) {
            return QStringLiteral("Click a baby");
        }
        if (time < 8.00) {
            return QStringLiteral("Click the next arrow");
        }
        if (time < 9.76) {
            return QStringLiteral("Click a page dot");
        }
        if (time < 12.32) {
            return QStringLiteral("Drag the window");
        }
        return QStringLiteral("Click the minus button");
    }
};

int run_clicks() {
    constexpr double kDemoStart = 16.0;
    PetWindow window(scene::Kind::Crab, true, 100, layout_for(100).width);
    QElapsedTimer show_clock;
    show_clock.start();
    view::DemoFrame initial = view::demo_frame(kDemoStart);
    window.set_sessions(initial.claude, kDemoStart);
    window.move(130, 130);
    window.show();
    send_click(window, dot_rect(layout_for(100), 0, 3).center());
    QEventLoop preroll;
    QTimer::singleShot(380, &preroll, &QEventLoop::quit);
    preroll.exec();
    ClicksDirector director(window);
    double next_update = 0.2;
    auto advance = [&](double elapsed) {
        double show_time = static_cast<double>(show_clock.elapsed()) / 1000.0;
        while (next_update <= show_time + 1e-9) {
            double demo_time = kDemoStart + next_update;
            feed_demo_frame(window, true, demo_time);
            next_update += 0.2;
        }
        director.advance(elapsed);
    };
    auto render = [&](double elapsed) { return director.render(elapsed); };
    return run_recording(14.0, advance, render);
}

}

int main(int argc, char** argv) {
    std::signal(SIGPIPE, SIG_IGN);
    if (argc != 2) {
        std::fprintf(stderr, "Usage: pets-recorder demo-crab|demo-whale|sizes|clicks\n");
        return 2;
    }
    std::string scene_name = argv[1];
    if (scene_name != "demo-crab" && scene_name != "demo-whale" && scene_name != "sizes" && scene_name != "clicks") {
        std::fprintf(stderr, "Usage: pets-recorder demo-crab|demo-whale|sizes|clicks\n");
        return 2;
    }
    int qt_argc = 1;
    char* qt_argv[] = {argv[0], nullptr};
    QApplication app(qt_argc, qt_argv);
    app.setQuitOnLastWindowClosed(false);
    if (scene_name == "demo-crab") {
        return run_demo(true);
    }
    if (scene_name == "demo-whale") {
        return run_demo(false);
    }
    if (scene_name == "sizes") {
        return run_sizes();
    }
    return run_clicks();
}
