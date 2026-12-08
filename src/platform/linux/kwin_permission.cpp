/**
 * @file src/platform/linux/kwin_permission.cpp
 * @brief Definitions for KWin's Wayland interface permission desktop file.
 */
// standard includes
#include <chrono>
#include <climits>
#include <format>
#include <fstream>
#include <memory>
#include <mutex>
#include <pwd.h>
#include <ranges>
#include <sstream>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

// lib includes
#include <lizardbyte/common/env.h>

// local includes
#include "kwin_permission.h"
#include "src/logging.h"

using namespace std::literals;

namespace kwin {
  namespace {
    std::mutex setup_mutex;
    bool initialized = false;
    bool create_file = true;

    /**
     * @brief The keys of a desktop file this helper reads.
     */
    struct desktop_entry_t {
      std::string exec;  ///< `Exec=` value.
      std::string interfaces;  ///< `X-KDE-Wayland-Interfaces=` value.
    };

    desktop_entry_t read_desktop_file(const std::filesystem::path &path) {
      desktop_entry_t entry;
      if (std::ifstream file(path); file.is_open()) {
        std::string line;
        while (std::getline(file, line)) {
          if (line.starts_with("Exec=")) {
            entry.exec = line.substr(5);
          } else if (line.starts_with("X-KDE-Wayland-Interfaces=")) {
            entry.interfaces = line.substr(25);
          }
        }
      }
      return entry;
    }

    bool is_permission_system_deactivated() {
      return lizardbyte::common::get_env("KWIN_WAYLAND_NO_PERMISSION_CHECKS") == "1";
    }

    std::filesystem::path get_home_dir() {
      if (std::string homedir = lizardbyte::common::get_env("HOME"); !homedir.empty()) {
        return homedir;
      }
      // Note: This should be thread-safe as we're always accessing the same entry for Sunshine
      return getpwuid(geteuid())->pw_dir;
    }

    std::filesystem::path get_xdg_user_applications_path() {
      // https://specifications.freedesktop.org/basedir-spec/basedir-spec-latest.html
      std::filesystem::path xdg_data_home;
      if (std::string dir = lizardbyte::common::get_env("XDG_DATA_HOME"); !dir.empty()) {
        xdg_data_home = std::filesystem::path(dir);
      } else {
        const auto homedir = get_home_dir();
        if (homedir.empty()) {
          return "";
        }
        xdg_data_home = std::filesystem::path(homedir) / ".local"sv / "share"sv;
      }
      return xdg_data_home / "applications";
    }

    std::string get_executable_full_path() {
      auto path_exe = std::make_unique<char[]>(PATH_MAX);
      const ssize_t len = readlink("/proc/self/exe", &path_exe[0], PATH_MAX - 1);
      if (len == -1) {
        return "";
      }
      return std::string(path_exe.get(), len);
    }

    bool check_kwin_system_permissions(const std::string_view &filenameprefix, const std::string_view &executablepath) {
      std::vector<std::string> xdg_data_dirs;
      if (const std::string e = lizardbyte::common::get_env("XDG_DATA_DIRS"); !e.empty()) {
        std::stringstream ss(e);
        std::string item;

        while (getline(ss, item, ':')) {
          xdg_data_dirs.push_back(item);
        }
      }
      // Use defaults from https://specifications.freedesktop.org/basedir/latest/ if ENV var was empty
      if (xdg_data_dirs.empty()) {
        xdg_data_dirs.emplace_back("/usr/local/share/");
        xdg_data_dirs.emplace_back("/usr/share/");
      }
      for (auto const &dir : xdg_data_dirs) {
        const auto filename = std::filesystem::path(dir) / "applications"sv / std::format("{}.desktop", filenameprefix);
        if (std::filesystem::exists(filename) && desktop_file_grants(filename, executablepath)) {
          BOOST_LOG(info) << "[kwin] Found matching system KWin desktop permission file: "sv << filename.string();
          return true;
        }
      }
      return false;
    }
  }  // namespace

  bool desktop_file_grants(const std::filesystem::path &path, std::string_view executable_path) {
    const auto entry = read_desktop_file(path);
    if (entry.exec.empty() || entry.exec != executable_path) {
      return false;
    }

    auto granted = entry.interfaces | std::views::split(',') | std::views::transform([](auto &&part) {
                     return std::string_view(part.begin(), part.end());
                   });
    return std::ranges::all_of(wayland_interfaces | std::views::split(','), [&granted](auto &&part) {
      return std::ranges::contains(granted, std::string_view(part.begin(), part.end()));
    });
  }

  void wayland_permission_t::setup() {
    std::lock_guard lock {setup_mutex};
    if (initialized) {
      return;
    }
    auto filenameprefix = std::format("{}.kwin", PROJECT_FQDN);
    auto executablepath = get_executable_full_path();

    // System: Check system XDG applications for permission (usually installed with Sunshine)
    if (check_kwin_system_permissions(filenameprefix, executablepath)) {
      create_file = false;
      initialized = true;
      return;
    }

    if (is_permission_system_deactivated()) {
      BOOST_LOG(info) << "[kwin] No permission desktop file necessary. KWin permission system deactivated.";
      create_file = false;
      initialized = true;
      return;
    }

    // User: Check and (if necessary) update user's XDG applications for permission
    auto user_applications = get_xdg_user_applications_path();
    if (user_applications.empty()) {
      BOOST_LOG(error) << "[kwin] Failed to determine user application directory. Cannot continue with permission setup.";
      return;
    }
    if (!std::filesystem::exists(user_applications) && !std::filesystem::create_directories(user_applications)) {
      BOOST_LOG(error) << "[kwin] Failed to create application directory. Cannot continue with permission setup.";
      create_file = false;
      initialized = true;
      return;
    }
    auto user_filepathprefix = (std::filesystem::path(user_applications) / filenameprefix).string();
    for (const auto &path : std::filesystem::directory_iterator(user_applications)) {
      // List existing files for prefix and check if they contain this executable or remove them
      const auto entry = path.path().string();
      if (!entry.starts_with(user_filepathprefix)) {
        continue;
      }
      const auto entry_executablepath = read_desktop_file(path.path()).exec;
      if (desktop_file_grants(path.path(), executablepath)) {
        BOOST_LOG(debug) << "[kwin] Ignoring current temporary KWin wayland permission file: "sv << entry;
        create_file = false;
        continue;
      }
      if (!entry_executablepath.empty() && entry_executablepath != executablepath && std::filesystem::exists(entry_executablepath)) {
        BOOST_LOG(debug) << "[kwin] Ignoring other valid temporary KWin wayland permission file: "sv << entry;
        continue;
      }
      if (std::filesystem::remove(path)) {
        BOOST_LOG(info) << "[kwin] Removed stale temporary KWin wayland permission file: "sv << entry << " executable: "sv << entry_executablepath;
      } else {
        BOOST_LOG(warning) << "[kwin] Failed to remove stale temporary KWin wayland permission file: "sv << entry << " executable: "sv << entry_executablepath;
      }
    }
    if (create_file) {
      // Generate a unique file identifier based on current unixtime
      auto user_filepathidentifier = std::chrono::system_clock::now().time_since_epoch() / std::chrono::milliseconds(1);
      auto user_filepath = std::format("{}{}.desktop", user_filepathprefix, user_filepathidentifier);
      std::ofstream filestream(user_filepath);
      if (filestream.is_open()) {
        filestream << "[Desktop Entry]" << std::endl
                   << "Exec=" << executablepath << std::endl
                   << "X-KDE-Wayland-Interfaces=" << wayland_interfaces << std::endl
                   << "Type=Application" << std::endl
                   << "Name="sv << PROJECT_FQDN << "-kwin-wayland-permission" << std::endl
                   << "Comment=Sunshine KWin Wayland permission" << std::endl
                   << "NoDisplay=true" << std::endl;
        filestream.close();
        // Give KWin time to catch up to the new desktop file
        BOOST_LOG(info) << "[kwin] Created temporary KWin wayland permission file: "sv << user_filepath << " - Waiting 3 seconds for KDE to pick up new file.";
        std::this_thread::sleep_for(std::chrono::milliseconds(3000));
      } else {
        BOOST_LOG(warning) << "[kwin] Failed to open temporary KWin wayland permission file: "sv << user_filepath;
      }
    }

    initialized = true;
  }

  bool wayland_permission_t::is_newly_initialized() {
    std::lock_guard lock {setup_mutex};
    return create_file;
  }
}  // namespace kwin
