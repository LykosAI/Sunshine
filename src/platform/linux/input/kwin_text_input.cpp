/**
 * @file src/platform/linux/input/kwin_text_input.cpp
 * @brief Definitions for typing text through KWin's fake input protocol.
 */
// standard includes
#include <cstring>
#include <format>

// lib includes
#include <lizardbyte/common/env.h>
#include <wayland-client.h>

// generated protocol header
#include <fake-input.h>

// local includes
#include "kwin_text_input.h"
#include "src/logging.h"
#include "src/platform/linux/kwin_permission.h"
#include "text_keysyms.h"

using namespace std::literals;

namespace kwin {
  namespace {
    constexpr std::uint32_t keysym_version = ORG_KDE_KWIN_FAKE_INPUT_KEYBOARD_KEYSYM_SINCE_VERSION;
  }  // namespace

  const wl_registry_listener text_input_t::registry_listener {
    .global = on_global,
    .global_remove = on_global_remove,
  };

  text_input_t::text_input_t() {
    std::lock_guard lock {mutex};
    connect();
  }

  text_input_t::~text_input_t() {
    std::lock_guard lock {mutex};
    disconnect();
  }

  bool text_input_t::type(std::string_view utf8) {
    std::lock_guard lock {mutex};
    if (!fake_input && (unsupported || !connect())) {
      return false;
    }

    const auto keysyms = platf::text_keysyms::keysyms_for_text(utf8);
    if (keysyms.empty()) {
      return true;
    }

    // Lets KWin read the uhid key events sent before this text first. libinput events reach
    // KWin's main thread through a queue, so this narrows that race rather than closing it.
    if (wl_display_roundtrip(display) < 0) {
      BOOST_LOG(warning) << "[kwin] Lost the Wayland connection for text input: "sv << std::strerror(wl_display_get_error(display));
      disconnect();
      set_path(false, "the Wayland connection failed");
      return false;
    }

    for (const auto keysym : keysyms) {
      org_kde_kwin_fake_input_keyboard_keysym(fake_input, keysym, WL_KEYBOARD_KEY_STATE_PRESSED);
      org_kde_kwin_fake_input_keyboard_keysym(fake_input, keysym, WL_KEYBOARD_KEY_STATE_RELEASED);
    }

    // Keys may already be typed, so a failure from here on is not handed to the fallback.
    if (wl_display_roundtrip(display) < 0) {
      BOOST_LOG(warning) << "[kwin] Lost the Wayland connection for text input: "sv << std::strerror(wl_display_get_error(display));
      disconnect();
      set_path(false, "the Wayland connection failed");
    }
    return true;
  }

  bool text_input_t::connect() {
    std::string display_name;
    if (!lizardbyte::common::get_env("WAYLAND_DISPLAY", display_name) || display_name.empty()) {
      unsupported = true;
      set_path(false, "WAYLAND_DISPLAY is not set");
      return false;
    }

    if (!bind(display_name)) {
      return false;
    }
    if (fake_input_version == 0 && kde_globals_seen) {
      // KWin 6.7 and older hide org_kde_kwin_fake_input from executables no desktop file grants it.
      disconnect();
      wayland_permission_t::setup();
      if (!bind(display_name)) {
        return false;
      }
    }

    if (!fake_input) {
      unsupported = true;
      const auto reason = fake_input_version > 0 ? std::format("KWin's org_kde_kwin_fake_input is version {}, keysyms need {} (KWin 6.5)", fake_input_version, keysym_version) :
                          kde_globals_seen       ? "KWin doesn't grant org_kde_kwin_fake_input; restart Sunshine if its permission desktop file was just written"s :
                                                   "the compositor has no org_kde_kwin_fake_input"s;
      disconnect();
      set_path(false, reason);
      return false;
    }

    org_kde_kwin_fake_input_authenticate(fake_input, "Sunshine", "Type text from Moonlight clients");
    if (wl_display_roundtrip(display) < 0) {
      disconnect();
      set_path(false, "the Wayland connection failed");
      return false;
    }
    set_path(true, {});
    return true;
  }

  bool text_input_t::bind(const std::string &display_name) {
    display = wl_display_connect(display_name.c_str());
    if (!display) {
      set_path(false, std::format("couldn't connect to Wayland display {}", display_name));
      return false;
    }

    fake_input_version = 0;
    kde_globals_seen = false;
    registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registry_listener, this);
    if (wl_display_roundtrip(display) < 0) {
      disconnect();
      set_path(false, "the Wayland connection failed");
      return false;
    }
    return true;
  }

  void text_input_t::on_global(void *data, wl_registry *registry, std::uint32_t name, const char *interface, std::uint32_t version) {
    auto *self = static_cast<text_input_t *>(data);
    const std::string_view interface_name {interface};
    if (interface_name == org_kde_kwin_fake_input_interface.name) {
      self->fake_input_version = version;
      if (version >= keysym_version) {
        self->fake_input = static_cast<org_kde_kwin_fake_input *>(wl_registry_bind(registry, name, &org_kde_kwin_fake_input_interface, keysym_version));
      }
    }
    if (interface_name.starts_with("org_kde_"sv) || interface_name.starts_with("kde_"sv)) {
      self->kde_globals_seen = true;
    }
  }

  void text_input_t::on_global_remove(void * /*data*/, wl_registry * /*registry*/, std::uint32_t /*name*/) {
  }

  void text_input_t::disconnect() {
    if (fake_input) {
      org_kde_kwin_fake_input_destroy(fake_input);
      fake_input = nullptr;
    }
    if (registry) {
      wl_registry_destroy(registry);
      registry = nullptr;
    }
    if (display) {
      wl_display_disconnect(display);
      display = nullptr;
    }
  }

  void text_input_t::set_path(bool available, std::string_view reason) {
    auto path = available ? "Typing text through KWin fake input keysyms"s : std::format("Typing text as Ctrl+Shift+U hex sequences: {}", reason);
    if (path != logged_path) {
      BOOST_LOG(info) << "[kwin] "sv << path;
      logged_path = std::move(path);
    }
  }
}  // namespace kwin
