# KWin text input

Moonlight clients send typed text as UTF-8 text events (`LiSendUtf8TextEvent`). On Linux,
libvirtualhid types each code point as Ctrl+Shift+U, its hex digits and Enter, which only GTK apps
with an input method understand. Everywhere else わ arrives as `308f`.

On this branch, `platf::unicode` first tries `kwin::text_input_t`, which sends each character as a
keysym through `org_kde_kwin_fake_input` version 6 (`keyboard_keysym`, KWin 6.5+). KWin types a
keysym its layout lacks by switching to a one-key keymap, sending the key, and restoring the keymap.
Sunshine logs the path in use once: `[kwin] Typing text through KWin fake input keysyms`, or the hex
fallback with its reason.

## Status: do not merge before KWin 6.9

On KWin 6.8.4 this path is worse than the hex fallback. KWin sends the keymap or modifier change and
its reset to the client before the key itself, so the client reads the key with the restored state:

- characters outside the layout (わ, é, 🌍) are dropped;
- characters that need Shift on the layout lag one key: `Hello, World! 123 ~` arrives as
  ``hEllo, wOrld1 123 ` ``.

KWin master fixes the reset order in `fa84ee1b` ("Reset custom symbol keymap more lazily",
2026-11-27), which is not on `Plasma/6.8`. KWin keeps advertising fake input version 6, so Sunshine
cannot tell a fixed KWin apart at runtime.

Plan: once KWin 6.9 (or a 6.8 release with `fa84ee1b`) runs on the test VM, repeat the KWrite and
Konsole checks (わ日本語, é, 🌍, shifted ASCII, key events right after text, backspace/text bursts),
then merge into `lykos-integration`.

KWin has no `zwp_virtual_keyboard_v1` server, so the wlroots/`wtype` approach is not available here.

## Permissions

KWin 6.7 and older grant `org_kde_kwin_fake_input` only to an executable whose desktop file lists it
in `X-KDE-Wayland-Interfaces`. `kwin::wayland_permission_t` (shared with KWin capture) writes
`zkde_screencast_unstable_v1,org_kde_kwin_fake_input` and replaces a file that lacks one. KWin 6.8
restricts these interfaces for Flatpak and Snap clients only.
