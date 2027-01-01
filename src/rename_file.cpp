#include "rename.hpp"
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>

namespace navigation {
namespace {
namespace fs = std::filesystem;

// Reserve a fresh directory on the target filesystem, never a predictable file.
struct Staging {
    fs::path dir;
    explicit Staging(const fs::path& parent) {
        std::random_device rd;
        for (int i = 0; i < 16; ++i) {
            dir = parent / (".bminor-" + std::to_string(rd()) + "-" + std::to_string(rd()));
            if (fs::create_directory(dir)) return;
        }
        throw std::runtime_error("Cannot reserve a temporary directory");
    }
    ~Staging() {
        std::error_code ignored;
        fs::remove(dir / "source", ignored);
        fs::remove(dir, ignored);
    }
};

void checkSnapshot(const fs::path& path, const std::string& before) {
    if (!fs::is_regular_file(fs::symlink_status(path)) || fs::hard_link_count(path) != 1)
        throw std::runtime_error("Expected a regular file with no links");
    std::ifstream in(path, std::ios::binary);
    if (!in || fs::file_size(path) != before.size())
        throw std::runtime_error("Source changed or cannot be read");
    std::string current(before.size(), '\0');
    if (!in.read(current.data(), static_cast<std::streamsize>(current.size())) ||
        current != before || in.peek() != std::char_traits<char>::eof() || in.bad())
        throw std::runtime_error("Source changed since preview");
}
} // namespace

void RenamePlan::apply() const {
    const fs::path path(file);
    checkSnapshot(path, before);
    const auto mode = fs::status(path).permissions();
    if ((mode & (fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write))
         == fs::perms::none) throw std::runtime_error("Source is read-only");
    Staging stage(path.parent_path());
#ifndef _WIN32
    fs::permissions(stage.dir, fs::perms::owner_all);
#endif
    const auto temp = stage.dir / "source";
    std::ofstream out;
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.open(temp, std::ios::binary);
    out.write(after.data(), static_cast<std::streamsize>(after.size()));
    out.close();
    fs::permissions(temp, mode & fs::perms::all);
    checkSnapshot(path, before);
    fs::rename(temp, path);
}
} // namespace navigation
