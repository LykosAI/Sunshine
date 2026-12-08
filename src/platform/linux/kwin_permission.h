/**
 * @file src/platform/linux/kwin_permission.h
 * @brief Declarations for KWin's Wayland interface permission desktop file.
 */
#pragma once

// standard includes
#include <filesystem>
#include <string_view>

namespace kwin {
  /**
   * @brief Restricted KWin interfaces Sunshine binds, as `X-KDE-Wayland-Interfaces` lists them.
   */
  inline constexpr std::string_view wayland_interfaces = "zkde_screencast_unstable_v1,org_kde_kwin_fake_input";

  /**
   * @brief Check whether a desktop file grants this executable every interface in `wayland_interfaces`.
   *
   * @param path Desktop file to read.
   * @param executable_path Absolute path of the Sunshine executable.
   * @return True when `Exec=` names the executable and `X-KDE-Wayland-Interfaces=` lists every interface.
   */
  bool desktop_file_grants(const std::filesystem::path &path, std::string_view executable_path);

  /**
   * @brief KWin Wayland interface permissions.
   *
   * KWin 6.7 and older grant restricted interfaces (`zkde_screencast_unstable_v1`,
   * `org_kde_kwin_fake_input`) only to executables named by the `Exec=` of a desktop file that
   * lists them in `X-KDE-Wayland-Interfaces`. KWin 6.8 restricts them for Flatpak and Snap
   * clients only.
   */
  class wayland_permission_t {
  public:
    /**
     * @brief Find a desktop file granting this executable the interfaces, or write one into the user's applications directory.
     *
     * Runs once per process; later calls return immediately. Writing a new file waits 3 seconds for KDE to index it.
     */
    static void setup();

    /**
     * @brief Check whether `setup()` wrote a new desktop file in this process.
     *
     * @return True when the file is new, so KWin may not have picked it up yet.
     */
    static bool is_newly_initialized();
  };
}  // namespace kwin
