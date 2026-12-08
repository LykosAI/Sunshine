/**
 * @file src/platform/linux/input/text_keysyms.h
 * @brief Declarations for turning UTF-8 text into X keysyms.
 */
#pragma once

// standard includes
#include <cstdint>
#include <string_view>
#include <vector>

namespace platf::text_keysyms {
  /**
   * @brief Decode UTF-8 into code points.
   *
   * Surrogate pairs encoded as two 3-byte sequences (CESU-8, as Java's modified UTF-8 writes
   * them) are combined into one code point. Malformed sequences and unpaired surrogates are
   * skipped.
   *
   * @param utf8 Text to decode.
   * @return Decoded code points, in order.
   */
  std::vector<char32_t> decode_utf8(std::string_view utf8);

  /**
   * @brief X keysym that types a code point.
   *
   * Latin-1 characters use their legacy keysyms, which every layout shares; tab, newline,
   * carriage return, backspace, escape and delete map to their function keysyms; any other
   * character uses its Unicode keysym (`0x1000000 + codepoint`).
   *
   * @param codepoint Code point to type.
   * @return The keysym, or 0 (`NoSymbol`) for control characters and invalid code points.
   */
  std::uint32_t keysym_for(char32_t codepoint);

  /**
   * @brief Keysyms that type a UTF-8 text event, in order.
   *
   * A CR LF pair becomes a single Return. Characters without a keysym are dropped.
   *
   * @param utf8 Text to type.
   * @return Keysyms to press and release, in order.
   */
  std::vector<std::uint32_t> keysyms_for_text(std::string_view utf8);
}  // namespace platf::text_keysyms
