/**
 * @file src/platform/linux/input/text_keysyms.cpp
 * @brief Definitions for turning UTF-8 text into X keysyms.
 */
// standard includes
#include <cstddef>
#include <optional>

// local includes
#include "text_keysyms.h"

namespace platf::text_keysyms {
  namespace {
    constexpr std::uint32_t unicode_keysym_offset = 0x1000000;
    constexpr std::uint32_t keysym_backspace = 0xff08;
    constexpr std::uint32_t keysym_tab = 0xff09;
    constexpr std::uint32_t keysym_return = 0xff0d;
    constexpr std::uint32_t keysym_escape = 0xff1b;
    constexpr std::uint32_t keysym_delete = 0xffff;

    bool is_high_surrogate(char32_t codepoint) {
      return codepoint >= 0xd800 && codepoint <= 0xdbff;
    }

    bool is_low_surrogate(char32_t codepoint) {
      return codepoint >= 0xdc00 && codepoint <= 0xdfff;
    }

    /**
     * @brief One UTF-8 sequence read from a byte position.
     */
    struct sequence_t {
      char32_t codepoint;  ///< Decoded value; surrogates are returned as-is.
      std::size_t length;  ///< Bytes consumed.
    };

    /**
     * @brief Read the sequence starting at `pos`, rejecting overlong forms and values past U+10FFFF.
     */
    std::optional<sequence_t> read_sequence(std::string_view utf8, std::size_t pos) {
      const auto lead = static_cast<unsigned char>(utf8[pos]);
      std::size_t length;
      char32_t codepoint;
      char32_t minimum;
      if (lead < 0x80) {
        return sequence_t {lead, 1};
      } else if ((lead & 0xe0) == 0xc0) {
        length = 2;
        codepoint = lead & 0x1f;
        minimum = 0x80;
      } else if ((lead & 0xf0) == 0xe0) {
        length = 3;
        codepoint = lead & 0x0f;
        minimum = 0x800;
      } else if ((lead & 0xf8) == 0xf0) {
        length = 4;
        codepoint = lead & 0x07;
        minimum = 0x10000;
      } else {
        return std::nullopt;
      }

      if (pos + length > utf8.size()) {
        return std::nullopt;
      }
      for (std::size_t i = 1; i < length; ++i) {
        const auto next = static_cast<unsigned char>(utf8[pos + i]);
        if ((next & 0xc0) != 0x80) {
          return std::nullopt;
        }
        codepoint = (codepoint << 6) | (next & 0x3f);
      }
      if (codepoint < minimum || codepoint > 0x10ffff) {
        return std::nullopt;
      }
      return sequence_t {codepoint, length};
    }
  }  // namespace

  std::vector<char32_t> decode_utf8(std::string_view utf8) {
    std::vector<char32_t> codepoints;
    codepoints.reserve(utf8.size());

    std::size_t pos = 0;
    while (pos < utf8.size()) {
      const auto sequence = read_sequence(utf8, pos);
      if (!sequence) {
        ++pos;
        continue;
      }
      pos += sequence->length;

      if (is_high_surrogate(sequence->codepoint)) {
        if (pos < utf8.size()) {
          if (const auto low = read_sequence(utf8, pos); low && is_low_surrogate(low->codepoint)) {
            pos += low->length;
            codepoints.push_back(0x10000 + ((sequence->codepoint - 0xd800) << 10) + (low->codepoint - 0xdc00));
          }
        }
        continue;
      }
      if (is_low_surrogate(sequence->codepoint)) {
        continue;
      }
      codepoints.push_back(sequence->codepoint);
    }

    return codepoints;
  }

  std::uint32_t keysym_for(char32_t codepoint) {
    switch (codepoint) {
      case U'\b':
        return keysym_backspace;
      case U'\t':
        return keysym_tab;
      case U'\n':
      case U'\r':
        return keysym_return;
      case 0x1b:
        return keysym_escape;
      case 0x7f:
        return keysym_delete;
      default:
        break;
    }

    if ((codepoint >= 0x20 && codepoint <= 0x7e) || (codepoint >= 0xa0 && codepoint <= 0xff)) {
      return codepoint;
    }
    if (codepoint < 0xa0 || codepoint > 0x10ffff || is_high_surrogate(codepoint) || is_low_surrogate(codepoint)) {
      return 0;
    }
    return unicode_keysym_offset + codepoint;
  }

  std::vector<std::uint32_t> keysyms_for_text(std::string_view utf8) {
    const auto codepoints = decode_utf8(utf8);

    std::vector<std::uint32_t> keysyms;
    keysyms.reserve(codepoints.size());
    for (std::size_t i = 0; i < codepoints.size(); ++i) {
      if (codepoints[i] == U'\r' && i + 1 < codepoints.size() && codepoints[i + 1] == U'\n') {
        continue;
      }
      if (const auto keysym = keysym_for(codepoints[i]); keysym != 0) {
        keysyms.push_back(keysym);
      }
    }
    return keysyms;
  }
}  // namespace platf::text_keysyms
