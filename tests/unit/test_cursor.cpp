/**
 * @file tests/unit/test_cursor.cpp
 * @brief Test src/cursor.*.
 */
// test includes
#include "../tests_common.h"

// standard includes
#include <array>
#include <cstdint>
#include <string>
#include <vector>

// local includes
#include <src/cursor.h>

namespace {
  std::vector<std::uint8_t> bytes(const std::string &message) {
    return {message.begin(), message.end()};
  }

  std::vector<std::uint8_t> pixels(std::size_t count, std::uint8_t seed) {
    std::vector<std::uint8_t> result(count);
    for (std::size_t i = 0; i < count; ++i) {
      result[i] = static_cast<std::uint8_t>(seed + i * 7);
    }
    return result;
  }
}  // namespace

TEST(CursorEncodeTest, ShapeHeaderMatchesSpec) {
  const cursor::shape_t shape {
    .id = 0x01020304,
    .width = 2,
    .height = 1,
    .hotspot_x = -1,
    .hotspot_y = 5,
    .pixels = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80},
  };

  const auto messages = cursor::encode_shape(shape, true);

  ASSERT_EQ(messages.size(), 1);
  const std::vector<std::uint8_t> expected {
    0x01,  // version
    0x03,  // flags: shape | visible
    28,
    0x00,  // header size
    0x04,
    0x03,
    0x02,
    0x01,  // shape id
    0x02,
    0x00,  // width
    0x01,
    0x00,  // height
    0xFF,
    0xFF,  // hotspot x = -1
    0x05,
    0x00,  // hotspot y
    0x08,
    0x00,
    0x00,
    0x00,  // total size
    0x00,
    0x00,
    0x00,
    0x00,  // offset
    0x08,
    0x00,  // chunk size
    0x00,
    0x00,  // pixel format: BGRA, straight alpha
    0x10,
    0x20,
    0x30,
    0x40,
    0x50,
    0x60,
    0x70,
    0x80,
  };
  EXPECT_EQ(bytes(messages[0]), expected);
}

TEST(CursorEncodeTest, HiddenShapeClearsVisibleFlag) {
  const cursor::shape_t shape {.id = 1, .width = 1, .height = 1, .hotspot_x = 0, .hotspot_y = 0, .pixels = {1, 2, 3, 4}};
  EXPECT_EQ(static_cast<std::uint8_t>(cursor::encode_shape(shape, false)[0][1]), 0x01);
}

TEST(CursorEncodeTest, ShapeChunksReassembleInOrder) {
  const cursor::shape_t shape {.id = 9, .width = 25, .height = 21, .hotspot_x = 3, .hotspot_y = 4, .pixels = pixels(25 * 21 * 4, 11)};

  const auto messages = cursor::encode_shape(shape, true, 1000);

  ASSERT_EQ(messages.size(), 3);
  std::vector<std::uint8_t> reassembled;
  for (const auto &message : messages) {
    const auto *header = reinterpret_cast<const std::uint8_t *>(message.data());
    const std::uint32_t total = header[16] | header[17] << 8 | header[18] << 16 | header[19] << 24;
    const std::uint32_t offset = header[20] | header[21] << 8 | header[22] << 16 | header[23] << 24;
    const std::uint16_t chunk = header[24] | header[25] << 8;
    EXPECT_EQ(total, shape.pixels.size());
    EXPECT_EQ(offset, reassembled.size());
    ASSERT_EQ(message.size(), cursor::shape_header_size + chunk);
    reassembled.insert(reassembled.end(), message.begin() + cursor::shape_header_size, message.end());
  }
  EXPECT_EQ(reassembled, shape.pixels);
}

TEST(CursorEncodeTest, PositionMatchesSpec) {
  const cursor::position_t position {
    .visible = true,
    .shape_id = 7,
    .seq = 0x11223344,
    .x = -2,
    .y = 300,
    .frame_width = 1920,
    .frame_height = 1080,
    .bitmap_scale = 0.5f,
  };

  const std::array<std::uint8_t, cursor::position_message_size> expected {
    0x01,  // version
    0x01,  // flags: visible
    0x00,
    0x08,  // bitmap scale: 0.5 * 4096
    0x07,
    0x00,
    0x00,
    0x00,  // shape id
    0x44,
    0x33,
    0x22,
    0x11,  // seq
    0xFE,
    0xFF,
    0xFF,
    0xFF,  // x = -2
    0x2C,
    0x01,
    0x00,
    0x00,  // y = 300
    0x80,
    0x07,  // frame width
    0x38,
    0x04,  // frame height
  };
  EXPECT_EQ(cursor::encode_position(position), expected);
}

TEST(CursorMappingTest, ScalesIntoSameAspectFrame) {
  const cursor::state_t state {.visible = true, .shape_id = 3, .x = 1000, .y = 500, .frame_width = 3840, .frame_height = 2160};

  const auto position = cursor::to_frame(state, 1920, 1080, 1);

  EXPECT_EQ(position.x, 500);
  EXPECT_EQ(position.y, 250);
  EXPECT_FLOAT_EQ(position.bitmap_scale, 0.5f);
  EXPECT_TRUE(position.visible);
  EXPECT_EQ(position.shape_id, 3);
}

TEST(CursorMappingTest, AddsLetterboxBorder) {
  // 16:9 capture in a 16:10 frame: 60 px bars above and below
  const cursor::state_t state {.visible = true, .x = 1000, .y = 500, .frame_width = 3840, .frame_height = 2160};

  const auto position = cursor::to_frame(state, 1920, 1200, 1);

  EXPECT_EQ(position.x, 500);
  EXPECT_EQ(position.y, 310);
}

TEST(CursorMappingTest, AddsPillarboxBorder) {
  // 16:10 capture in a 16:9 frame: scale 0.675, 96 px bars left and right
  const cursor::state_t state {.visible = true, .x = 0, .y = 1600, .frame_width = 2560, .frame_height = 1600};

  const auto position = cursor::to_frame(state, 1920, 1080, 1);

  EXPECT_EQ(position.x, 96);
  EXPECT_EQ(position.y, 1080);
  EXPECT_FLOAT_EQ(position.bitmap_scale, 0.675f);
}

TEST(CursorMappingTest, UnknownFrameIsHidden) {
  const cursor::state_t state {.visible = true, .x = 10, .y = 10};

  EXPECT_FALSE(cursor::to_frame(state, 1920, 1080, 1).visible);
}

TEST(CursorChannelTest, IdenticalShapesShareAnId) {
  cursor::channel_t channel;

  const auto arrow = channel.add_shape(2, 2, 0, 0, pixels(16, 1));
  const auto same_arrow = channel.add_shape(2, 2, 0, 0, pixels(16, 1));
  const auto moved_hotspot = channel.add_shape(2, 2, 1, 0, pixels(16, 1));
  const auto other = channel.add_shape(2, 2, 0, 0, pixels(16, 2));

  EXPECT_EQ(arrow, same_arrow);
  EXPECT_NE(arrow, moved_hotspot);
  EXPECT_NE(arrow, other);
  EXPECT_NE(moved_hotspot, other);
  ASSERT_NE(channel.shape(other), nullptr);
  EXPECT_EQ(channel.shape(other)->pixels, pixels(16, 2));
}

TEST(CursorChannelTest, EvictedShapeGetsANewId) {
  cursor::channel_t channel;

  const auto first = channel.add_shape(1, 1, 0, 0, pixels(4, 0));
  for (std::size_t i = 1; i <= cursor::max_shapes; ++i) {
    channel.add_shape(1, 1, static_cast<std::int16_t>(i), 0, pixels(4, 0));
  }

  EXPECT_EQ(channel.shape(first), nullptr);
  EXPECT_GT(channel.add_shape(1, 1, 0, 0, pixels(4, 0)), cursor::max_shapes);
}

TEST(CursorChannelTest, OnlyChangesAdvanceTheRevision) {
  cursor::channel_t channel;
  const cursor::state_t state {.visible = true, .shape_id = 1, .x = 5, .y = 6, .frame_width = 100, .frame_height = 100};

  channel.publish(state);
  const auto first = channel.wait(0, std::chrono::milliseconds {0});
  channel.publish(state);
  const auto repeated = channel.wait(first.revision, std::chrono::milliseconds {0});
  channel.publish({.visible = false, .shape_id = 1, .x = 5, .y = 6, .frame_width = 100, .frame_height = 100});
  const auto hidden = channel.wait(first.revision, std::chrono::milliseconds {0});

  EXPECT_EQ(first.revision, 1);
  EXPECT_EQ(first.state, state);
  EXPECT_EQ(repeated.revision, first.revision);
  EXPECT_EQ(hidden.revision, 2);
  EXPECT_FALSE(hidden.state.visible);
}

TEST(CursorPixelTest, UnpremultipliesIntoBgra) {
  // Two rows of one pixel each, 4 bytes of row padding: RGBA premultiplied, as KWin sends it
  const std::vector<std::uint8_t> rgba {
    100,
    50,
    0,
    128,
    0xEE,
    0xEE,
    0xEE,
    0xEE,  // half-transparent orange
    10,
    20,
    30,
    255,
    0xEE,
    0xEE,
    0xEE,
    0xEE,  // opaque
  };

  const auto bgra = cursor::unpremultiply_to_bgra(rgba.data(), 1, 2, 8, {.r = 0, .g = 1, .b = 2, .a = 3});

  const std::vector<std::uint8_t> expected {0, 100, 199, 128, 30, 20, 10, 255};
  EXPECT_EQ(bgra, expected);
}

TEST(CursorPixelTest, TransparentPixelsAreZero) {
  const std::vector<std::uint8_t> argb {0, 40, 50, 60};

  EXPECT_EQ(cursor::unpremultiply_to_bgra(argb.data(), 1, 1, 4, {.r = 1, .g = 2, .b = 3, .a = 0}), (std::vector<std::uint8_t> {0, 0, 0, 0}));
}
