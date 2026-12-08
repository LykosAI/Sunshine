/**
 * @file src/platform/linux/input/kwin_text_input.h
 * @brief Declarations for typing text through KWin's fake input protocol.
 */
#pragma once

// standard includes
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>

struct wl_display;
struct wl_registry;
struct wl_registry_listener;
struct org_kde_kwin_fake_input;

namespace kwin {
  /**
   * @brief Types text as keysyms through `org_kde_kwin_fake_input` version 6 (KWin 6.5+).
   *
   * KWin types a keysym its layout lacks by switching to a one-key keymap and back, so any
   * character reaches any application, with or without an input method. One Wayland
   * connection is kept for the life of the object; it is reopened only after it fails.
   */
  class text_input_t {
  public:
    /**
     * @brief Connect to KWin and log which text input path is in use.
     */
    text_input_t();
    ~text_input_t();

    text_input_t(const text_input_t &) = delete;
    text_input_t &operator=(const text_input_t &) = delete;

    /**
     * @brief Type UTF-8 text.
     *
     * Returns once KWin has processed every key, so key events sent afterwards follow the text.
     *
     * @param utf8 Text to type.
     * @return False when KWin's keysym input is unavailable; nothing was typed and the caller should fall back.
     */
    bool type(std::string_view utf8);

  private:
    bool connect();
    bool bind(const std::string &display_name);
    void disconnect();
    void set_path(bool available, std::string_view reason);

    static void on_global(void *data, wl_registry *registry, std::uint32_t name, const char *interface, std::uint32_t version);
    static void on_global_remove(void *data, wl_registry *registry, std::uint32_t name);
    static const wl_registry_listener registry_listener;

    std::mutex mutex;
    wl_display *display = nullptr;
    wl_registry *registry = nullptr;
    org_kde_kwin_fake_input *fake_input = nullptr;
    std::uint32_t fake_input_version = 0;
    bool kde_globals_seen = false;
    bool unsupported = false;  ///< The compositor has no keysym input; stop asking.
    std::string logged_path;
  };
}  // namespace kwin
