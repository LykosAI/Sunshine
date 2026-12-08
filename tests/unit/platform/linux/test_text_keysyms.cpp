/**
 * @file tests/unit/platform/linux/test_text_keysyms.cpp
 * @brief Test turning UTF-8 text events into X keysyms.
 */
#ifdef SUNSHINE_BUILD_WAYLAND

  // standard includes
  #include <cstdint>
  #include <string>
  #include <vector>

  // lib includes
  #include <gtest/gtest.h>

  // local includes
  #include "src/platform/linux/input/text_keysyms.h"

using platf::text_keysyms::decode_utf8;
using platf::text_keysyms::keysyms_for_text;

namespace {
  using keysyms_t = std::vector<std::uint32_t>;

  constexpr std::uint32_t unicode_keysym(char32_t codepoint) {
    return 0x1000000 + codepoint;
  }
}  // namespace

TEST(TextKeysymsTest, TypesHiraganaAsItsUnicodeKeysym) {
  EXPECT_EQ(keysyms_for_text("わ"), (keysyms_t {unicode_keysym(0x308f)}));
}

TEST(TextKeysymsTest, TypesEmojiOutsideTheBmp) {
  EXPECT_EQ(keysyms_for_text("🌍"), (keysyms_t {unicode_keysym(0x1f30d)}));
}

TEST(TextKeysymsTest, TypesLatin1WithLegacyKeysyms) {
  EXPECT_EQ(keysyms_for_text("aZ é~ÿ"), (keysyms_t {'a', 'Z', ' ', 0xe9, '~', 0xff}));
}

TEST(TextKeysymsTest, KeepsMixedTextInOrder) {
  EXPECT_EQ(
    keysyms_for_text("a日本語!€"),
    (keysyms_t {'a', unicode_keysym(0x65e5), unicode_keysym(0x672c), unicode_keysym(0x8a9e), '!', unicode_keysym(0x20ac)})
  );
}

TEST(TextKeysymsTest, TypesCombiningMarksAfterTheirBase) {
  EXPECT_EQ(keysyms_for_text("é"), (keysyms_t {'e', unicode_keysym(0x301)}));
}

TEST(TextKeysymsTest, CombinesCesu8SurrogatePairs) {
  // U+1F30D as Java's modified UTF-8 writes it: two 3-byte surrogates.
  const std::string cesu8 {"\xed\xa0\xbc\xed\xbc\x8d"};
  EXPECT_EQ(decode_utf8(cesu8), (std::vector<char32_t> {0x1f30d}));
  EXPECT_EQ(keysyms_for_text(cesu8), (keysyms_t {unicode_keysym(0x1f30d)}));
}

TEST(TextKeysymsTest, DropsUnpairedSurrogates) {
  const std::string lone_high {
    "\xed\xa0\xbc"
    "a"
  };
  const std::string lone_low {
    "b"
    "\xed\xbc\x8d"
  };
  EXPECT_EQ(keysyms_for_text(lone_high), (keysyms_t {'a'}));
  EXPECT_EQ(keysyms_for_text(lone_low), (keysyms_t {'b'}));
}

TEST(TextKeysymsTest, SkipsMalformedBytesAndKeepsTheRest) {
  const std::string bad_continuation {
    "x\xe3\x81"
    "y"
  };
  const std::string overlong_slash {
    "\xc0\xaf"
    "z"
  };
  const std::string truncated_tail {"w\xf0\x9f\x8c"};
  const std::string past_max {
    "\xf4\x90\x80\x80"
    "v"
  };
  EXPECT_EQ(keysyms_for_text(bad_continuation), (keysyms_t {'x', 'y'}));
  EXPECT_EQ(keysyms_for_text(overlong_slash), (keysyms_t {'z'}));
  EXPECT_EQ(keysyms_for_text(truncated_tail), (keysyms_t {'w'}));
  EXPECT_EQ(keysyms_for_text(past_max), (keysyms_t {'v'}));
}

TEST(TextKeysymsTest, MapsControlCharactersToFunctionKeysyms) {
  EXPECT_EQ(keysyms_for_text("a\r\nb\nc\rd\te"), (keysyms_t {'a', 0xff0d, 'b', 0xff0d, 'c', 0xff0d, 'd', 0xff09, 'e'}));
  EXPECT_EQ(keysyms_for_text("\b\x1b\x7f"), (keysyms_t {0xff08, 0xff1b, 0xffff}));
}

TEST(TextKeysymsTest, DropsOtherControlCharacters) {
  EXPECT_EQ(keysyms_for_text("\x01"
                             "a"
                             "\u0085"
                             "b"),
            (keysyms_t {'a', 'b'}));
}

#endif
