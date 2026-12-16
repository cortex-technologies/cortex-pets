#include "core/claude_transcript.hpp"

#include "core/files.hpp"
#include "core/text.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>

#include <sys/stat.h>

namespace pets {

namespace {

constexpr std::uint64_t kMaxLine = 8 * 1024 * 1024;
constexpr std::uint64_t kChunk = 1024 * 1024;
constexpr std::uint64_t kTailBytes = 400 * 1024;

bool stat_file(const std::filesystem::path& path, struct stat& info) {
    return ::stat(path.c_str(), &info) == 0;
}

double mtime_seconds(const struct stat& info) {
    return static_cast<double>(info.st_mtim.tv_sec) + static_cast<double>(info.st_mtim.tv_nsec) / 1e9;
}

std::string read_small_file(const std::filesystem::path& path) {
    std::optional<std::string> content = read_file(path);
    return content ? *content : std::string();
}

std::string ascii_lower(std::string value) {
    for (char& c : value) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return value;
}

bool contains_compact(const std::string& name) {
    return ascii_lower(name).find("compact") != std::string::npos;
}

std::filesystem::path subagents_dir_for(const std::filesystem::path& transcript) {
    std::string text = transcript.string();
    if (text.size() >= 6 && text.compare(text.size() - 6, 6, ".jsonl") == 0) {
        text.erase(text.size() - 6);
    }
    return std::filesystem::path(text) / "subagents";
}

std::filesystem::path meta_path_for(const std::filesystem::path& path) {
    std::filesystem::path meta = path;
    meta.replace_extension(".meta.json");
    return meta;
}

bool is_helper_file(const std::filesystem::path& path) {
    std::string name = path.filename().string();
    if (name.size() <= 12)
        return false;
    if (name.rfind("agent-", 0) != 0)
        return false;
    if (name.compare(name.size() - 6, 6, ".jsonl") != 0)
        return false;
    return !contains_compact(name);
}

std::string helper_id_for(const std::filesystem::path& path) {
    std::string name = path.filename().string();
    if (name.size() > 6)
        name.erase(name.size() - 6);
    return name;
}

}

TranscriptTitles find_titles(const std::filesystem::path& path, std::uint64_t end_offset) {
    TranscriptTitles titles;
    if (end_offset == 0)
        return titles;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return titles;
    std::string line;
    bool discarding = false;
    std::string chunk;
    std::uint64_t remaining = end_offset;
    while (remaining > 0) {
        std::uint64_t want = std::min<std::uint64_t>(kChunk, remaining);
        chunk.resize(static_cast<std::size_t>(want));
        in.read(chunk.data(), static_cast<std::streamsize>(want));
        std::streamsize got = in.gcount();
        if (got <= 0)
            break;
        remaining -= static_cast<std::uint64_t>(got);
        chunk.resize(static_cast<std::size_t>(got));
        std::size_t start = 0;
        while (start < chunk.size()) {
            std::size_t newline = chunk.find('\n', start);
            std::size_t length = newline == std::string::npos ? chunk.size() - start : newline - start;
            if (!discarding) {
                if (line.size() + length <= kMaxLine)
                    line.append(chunk, start, length);
                else {
                    line.clear();
                    discarding = true;
                }
            }
            if (newline == std::string::npos)
                break;
            if (!discarding && line.find("-title\"") != std::string::npos) {
                nlohmann::json value = parse_json_safe(line);
                if (value.is_object()) {
                    std::string type;
                    if (value.contains("type") && value["type"].is_string())
                        type = value["type"].get<std::string>();
                    std::string title;
                    if (type == "custom-title") {
                        if (value.contains("customTitle") && value["customTitle"].is_string())
                            title = value["customTitle"].get<std::string>();
                        else if (value.contains("custom_title") && value["custom_title"].is_string())
                            title = value["custom_title"].get<std::string>();
                    } else if (type == "ai-title") {
                        if (value.contains("aiTitle") && value["aiTitle"].is_string())
                            title = value["aiTitle"].get<std::string>();
                        else if (value.contains("ai_title") && value["ai_title"].is_string())
                            title = value["ai_title"].get<std::string>();
                    }
                    if (title.empty() && value.contains("title") && value["title"].is_string())
                        title = value["title"].get<std::string>();
                    if (!title.empty()) {
                        if (type == "custom-title")
                            titles.custom = title;
                        else if (type == "ai-title")
                            titles.ai = title;
                    }
                }
            }
            line.clear();
            discarding = false;
            start = newline + 1;
        }
    }
    return titles;
}

double parse_timestamp(const std::string& text) {
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    double second = 0;
    int consumed = 0;
    if (std::sscanf(text.c_str(), "%d-%d-%dT%d:%d:%lf%n", &year, &month, &day, &hour, &minute, &second, &consumed) !=
        6) {
        return 0;
    }
    if (consumed <= 0)
        return 0;
    double offset = 0;
    std::string rest;
    if (consumed < static_cast<int>(text.size()))
        rest = text.substr(static_cast<std::size_t>(consumed));
    if (!rest.empty() && rest[0] != 'Z') {
        if (rest[0] == '+' || rest[0] == '-') {
            int oh = 0;
            int om = 0;
            if (std::sscanf(rest.c_str() + 1, "%d:%d", &oh, &om) == 2) {
                offset = oh * 3600 + om * 60;
                if (rest[0] == '-')
                    offset = -offset;
            }
        }
    }
    int y = year;
    unsigned m = static_cast<unsigned>(month);
    unsigned d = static_cast<unsigned>(day);
    if (m == 0 || m > 12 || d == 0 || d > 31)
        return 0;
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    const long days = era * 146097L + static_cast<long>(doe) - 719468L;
    double seconds = static_cast<double>(days) * 86400.0 + hour * 3600.0 + minute * 60.0 + second - offset;
    return seconds;
}

LineReader::LineReader(std::filesystem::path path, std::uint64_t initial_bytes) {
    reset(std::move(path), initial_bytes);
}

void LineReader::reset(std::filesystem::path path, std::uint64_t initial_bytes) {
    path_ = std::move(path);
    initial_bytes_ = initial_bytes;
    initialized_ = false;
    pos_ = 0;
    skip_first_ = false;
    discarding_ = false;
    rest_.clear();
}

const std::filesystem::path& LineReader::path() const {
    return path_;
}

bool LineReader::has_path() const {
    return !path_.empty();
}

std::vector<std::string> LineReader::poll() {
    std::vector<std::string> lines;
    if (path_.empty())
        return lines;
    struct stat info {};
    if (!stat_file(path_, info))
        return lines;
    std::uint64_t size = static_cast<std::uint64_t>(info.st_size);
    if (!initialized_) {
        initialized_ = true;
        if (initial_bytes_ > 0 && initial_bytes_ < size) {
            pos_ = size - initial_bytes_;
            skip_first_ = pos_ > 0;
        } else {
            pos_ = 0;
            skip_first_ = false;
        }
    } else if (size < pos_) {
        pos_ = 0;
        skip_first_ = false;
        discarding_ = false;
        rest_.clear();
    }
    if (size <= pos_)
        return lines;
    std::ifstream in(path_, std::ios::binary);
    if (!in)
        return lines;
    in.seekg(static_cast<std::streamoff>(pos_));
    if (!in)
        return lines;
    std::uint64_t remaining = size - pos_;
    while (remaining > 0) {
        std::uint64_t want = std::min<std::uint64_t>(kChunk, remaining);
        std::string chunk;
        chunk.resize(static_cast<std::size_t>(want));
        in.read(chunk.data(), static_cast<std::streamsize>(want));
        std::streamsize got = in.gcount();
        if (got <= 0)
            break;
        chunk.resize(static_cast<std::size_t>(got));
        pos_ += static_cast<std::uint64_t>(got);
        remaining -= static_cast<std::uint64_t>(got);
        std::size_t begin = 0;
        if (skip_first_) {
            std::size_t nl = chunk.find('\n');
            if (nl == std::string::npos)
                continue;
            skip_first_ = false;
            begin = nl + 1;
        } else if (discarding_) {
            std::size_t nl = chunk.find('\n');
            if (nl == std::string::npos)
                continue;
            discarding_ = false;
            begin = nl + 1;
        }
        if (begin >= chunk.size())
            continue;
        rest_.append(chunk, begin, chunk.size() - begin);
        std::size_t start = 0;
        while (true) {
            std::size_t nl = rest_.find('\n', start);
            if (nl == std::string::npos)
                break;
            std::size_t len = nl - start;
            if (len <= kMaxLine)
                lines.push_back(rest_.substr(start, len));
            start = nl + 1;
        }
        if (start > 0)
            rest_.erase(0, start);
        if (rest_.size() > kMaxLine) {
            discarding_ = true;
            rest_.clear();
        }
    }
    return lines;
}

void ClaudeTranscript::set_reader(const std::filesystem::path& path, std::uint64_t initial_bytes) {
    transcript_ = path;
    reader_.reset(path, initial_bytes);
    has_reader_ = true;
    pending_title_entries_.clear();
    std::string key = path.string();
    if (scanned_title_paths_.count(key))
        return;
    struct stat info {};
    if (!stat_file(path, info))
        return;
    std::uint64_t size = static_cast<std::uint64_t>(info.st_size);
    if (size <= kTailBytes)
        return;
    scanned_title_paths_.insert(key);
    TranscriptTitles titles = find_titles(path, size - kTailBytes);
    if (!titles.custom.empty()) {
        nlohmann::json entry = nlohmann::json::object();
        entry["type"] = "custom-title";
        entry["customTitle"] = titles.custom;
        pending_title_entries_.push_back(std::move(entry));
    }
    if (!titles.ai.empty()) {
        nlohmann::json entry = nlohmann::json::object();
        entry["type"] = "ai-title";
        entry["aiTitle"] = titles.ai;
        pending_title_entries_.push_back(std::move(entry));
    }
}

void ClaudeTranscript::reset_prompt(const std::filesystem::path& path, double started) {
    started_ = started;
    helpers_.clear();
    past_.clear();
    if (path.empty())
        return;
    if (!has_reader_ || reader_.path() != path) {
        set_reader(path, kTailBytes);
    }
}

void ClaudeTranscript::ensure(const std::filesystem::path& path, double started) {
    if (path.empty())
        return;
    started_ = started;
    if (!has_reader_ || reader_.path() != path) {
        helpers_.clear();
        past_.clear();
        set_reader(path, kTailBytes);
    }
}

bool ClaudeTranscript::has_transcript() const {
    return has_reader_ && reader_.has_path();
}

std::vector<nlohmann::json> ClaudeTranscript::poll_entries() {
    std::vector<nlohmann::json> entries;
    if (!pending_title_entries_.empty()) {
        entries = std::move(pending_title_entries_);
        pending_title_entries_.clear();
    }
    if (!has_reader_)
        return entries;
    std::vector<std::string> lines = reader_.poll();
    entries.reserve(lines.size());
    for (std::string& line : lines) {
        if (line.empty())
            continue;
        nlohmann::json value = parse_json_safe(line);
        if (value.is_discarded() || !value.is_object())
            continue;
        entries.push_back(std::move(value));
    }
    return entries;
}

std::vector<Helper> ClaudeTranscript::poll_helpers(double started) {
    std::vector<Helper> active;
    if (!has_reader_ || transcript_.empty())
        return active;
    std::filesystem::path dir = subagents_dir_for(transcript_);
    std::error_code ec;
    if (std::filesystem::is_directory(dir, ec)) {
        std::vector<std::filesystem::path> found;
        std::filesystem::recursive_directory_iterator it(
            dir, std::filesystem::directory_options::skip_permission_denied, ec);
        std::filesystem::recursive_directory_iterator end;
        while (!ec && it != end) {
            const auto& entry = *it;
            std::error_code type_ec;
            if (entry.is_regular_file(type_ec) && !type_ec && is_helper_file(entry.path())) {
                struct stat info {};
                if (stat_file(entry.path(), info) && mtime_seconds(info) > started) {
                    found.push_back(entry.path());
                }
            }
            it.increment(ec);
        }
        std::sort(found.begin(), found.end());
        for (const auto& path : found) {
            std::string id = helper_id_for(path);
            bool known = false;
            for (const auto& h : helpers_) {
                if (h.id == id && h.path == path) {
                    known = true;
                    break;
                }
            }
            if (known)
                continue;
            std::string key = path.string();
            if (past_.count(key))
                continue;
            HelperFile file;
            file.id = id;
            file.path = path;
            file.reader = LineReader(path, kTailBytes);
            helpers_.push_back(std::move(file));
        }
    }
    for (auto it = helpers_.begin(); it != helpers_.end();) {
        HelperFile& h = *it;
        if (!h.done) {
            std::string meta_text = read_small_file(meta_path_for(h.path));
            if (!meta_text.empty()) {
                nlohmann::json meta = parse_json_safe(meta_text);
                if (meta.is_object()) {
                    if (meta.contains("model") && meta["model"].is_string() &&
                        !meta["model"].get<std::string>().empty()) {
                        h.model = model_name(meta["model"].get<std::string>());
                    }
                    if (meta.contains("finished") && meta["finished"].is_boolean() && meta["finished"].get<bool>()) {
                        h.done = true;
                    }
                }
            }
        }
        std::vector<std::string> lines = h.reader.poll();
        for (const std::string& line : lines) {
            if (line.find("\"message\"") == std::string::npos)
                continue;
            nlohmann::json value = parse_json_safe(line);
            if (!value.is_object() || !value.contains("message") || !value["message"].is_object())
                continue;
            const nlohmann::json& message = value["message"];
            if (message.contains("model") && message["model"].is_string() &&
                !message["model"].get<std::string>().empty()) {
                h.model = model_name(message["model"].get<std::string>());
            }
            std::string last_tool;
            if (message.contains("content") && message["content"].is_array()) {
                for (const auto& block : message["content"]) {
                    if (block.is_object() && block.value("type", "") == "tool_use" && block.contains("name") &&
                        block["name"].is_string()) {
                        last_tool = block["name"].get<std::string>();
                    }
                }
            }
            h.mood = last_tool.empty() ? "think" : mood_of_tool(last_tool);
            if (message.value("role", "") == "assistant" && message.contains("stop_reason") &&
                !message["stop_reason"].is_null()) {
                if (!message["stop_reason"].is_string() || message["stop_reason"].get<std::string>() != "tool_use") {
                    h.done = true;
                }
            }
        }
        if (h.done) {
            past_.insert(h.path.string());
            it = helpers_.erase(it);
            continue;
        }
        Helper out;
        out.id = h.id;
        out.model = h.model;
        out.mood = h.mood;
        active.push_back(out);
        ++it;
    }
    return active;
}

}
