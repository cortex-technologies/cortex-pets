#pragma once
#include "core/session.hpp"

#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace pets {

double parse_timestamp(const std::string& text);

struct TranscriptTitles {
    std::string custom;
    std::string ai;
};

TranscriptTitles find_titles(const std::filesystem::path& path, std::uint64_t end_offset);

class LineReader {
public:
    LineReader() = default;
    LineReader(std::filesystem::path path, std::uint64_t initial_bytes);
    void reset(std::filesystem::path path, std::uint64_t initial_bytes);
    const std::filesystem::path& path() const;
    bool has_path() const;
    std::vector<std::string> poll();

private:
    std::filesystem::path path_;
    std::uint64_t initial_bytes_ = 0;
    bool initialized_ = false;
    std::uint64_t pos_ = 0;
    bool skip_first_ = false;
    bool discarding_ = false;
    std::string rest_;
};

class ClaudeTranscript {
public:
    ClaudeTranscript() = default;
    void set_reader(const std::filesystem::path& path, std::uint64_t initial_bytes);
    void reset_prompt(const std::filesystem::path& path, double started);
    void ensure(const std::filesystem::path& path, double started);
    std::vector<nlohmann::json> poll_entries();
    std::vector<Helper> poll_helpers(double started);
    bool has_transcript() const;

private:
    struct HelperFile {
        std::string id;
        std::filesystem::path path;
        LineReader reader;
        std::string model;
        std::string mood = "think";
        bool done = false;
    };
    std::filesystem::path transcript_;
    LineReader reader_;
    bool has_reader_ = false;
    double started_ = 0;
    std::vector<HelperFile> helpers_;
    std::set<std::string> past_;
    std::set<std::string> scanned_title_paths_;
    std::vector<nlohmann::json> pending_title_entries_;
};

}
