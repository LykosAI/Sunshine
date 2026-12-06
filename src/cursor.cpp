/**
 * @file src/cursor.cpp
 * @brief Definitions for the host cursor channel and its control-stream messages.
 */
// standard includes
#include <algorithm>
#include <cmath>
#include <functional>
#include <string_view>

// local includes
#include "cursor.h"
#include "video.h"

namespace cursor {
  namespace {
    constexpr std::uint8_t protocol_version = 1;
    constexpr std::uint8_t shape_flag_shape = 0x01;
    constexpr std::uint8_t shape_flag_visible = 0x02;
    constexpr std::uint16_t pixel_format_bgra_straight = 0;
    constexpr std::uint8_t position_flag_visible = 0x01;
    constexpr float bitmap_scale_unit = 4096.0f;

    template<class T>
    void put_le(std::uint8_t *out, std::size_t &offset, const T value) {
      const auto bits = static_cast<std::make_unsigned_t<T>>(value);
      for (std::size_t i = 0; i < sizeof(T); ++i) {
        out[offset++] = static_cast<std::uint8_t>(bits >> (8 * i));
      }
    }

    std::size_t hash_shape(std::uint16_t width, std::uint16_t height, std::int16_t hotspot_x, std::int16_t hotspot_y, const std::vector<std::uint8_t> &pixels) {
      std::size_t hash = std::hash<std::string_view> {}(std::string_view {reinterpret_cast<const char *>(pixels.data()), pixels.size()});
      for (const std::size_t value : {std::size_t {width}, std::size_t {height}, static_cast<std::size_t>(hotspot_x), static_cast<std::size_t>(hotspot_y)}) {
        hash ^= value + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
      }
      return hash;
    }
  }  // namespace

  std::vector<std::uint8_t> unpremultiply_to_bgra(const std::uint8_t *pixels, int width, int height, int stride, pixel_layout_t layout) {
    std::vector<std::uint8_t> result(static_cast<std::size_t>(width) * height * 4);
    auto *out = result.data();
    for (int y = 0; y < height; ++y) {
      const auto *row = pixels + static_cast<std::ptrdiff_t>(y) * stride;
      for (int x = 0; x < width; ++x, out += 4) {
        const auto *pixel = row + x * 4;
        const unsigned alpha = pixel[layout.a];
        if (alpha == 0) {
          continue;
        }
        const auto straight = [alpha](unsigned channel) {
          return static_cast<std::uint8_t>(std::min(255u, (channel * 255 + alpha / 2) / alpha));
        };
        out[0] = straight(pixel[layout.b]);
        out[1] = straight(pixel[layout.g]);
        out[2] = straight(pixel[layout.r]);
        out[3] = static_cast<std::uint8_t>(alpha);
      }
    }
    return result;
  }

  std::uint32_t channel_t::add_shape(std::uint16_t width, std::uint16_t height, std::int16_t hotspot_x, std::int16_t hotspot_y, std::vector<std::uint8_t> pixels) {
    const auto hash = hash_shape(width, height, hotspot_x, hotspot_y, pixels);

    std::scoped_lock lock {mutex};
    for (const auto &[entry_hash, shape] : shapes) {
      if (entry_hash == hash && shape->width == width && shape->height == height && shape->hotspot_x == hotspot_x && shape->hotspot_y == hotspot_y && shape->pixels == pixels) {
        return shape->id;
      }
    }

    if (shapes.size() >= max_shapes) {
      shapes.erase(shapes.begin());
    }
    const auto id = next_id++;
    shapes.push_back({hash, std::make_shared<const shape_t>(shape_t {id, width, height, hotspot_x, hotspot_y, std::move(pixels)})});
    return id;
  }

  std::shared_ptr<const shape_t> channel_t::shape(std::uint32_t id) const {
    std::scoped_lock lock {mutex};
    const auto it = std::ranges::find_if(shapes, [id](const auto &entry) {
      return entry.shape->id == id;
    });
    return it == shapes.end() ? nullptr : it->shape;
  }

  void channel_t::publish(const state_t &new_state) {
    {
      std::scoped_lock lock {mutex};
      if (new_state == state) {
        return;
      }
      state = new_state;
      ++revision;
    }
    changed.notify_all();
  }

  snapshot_t channel_t::wait(std::uint64_t seen_revision, std::chrono::milliseconds timeout) const {
    std::unique_lock lock {mutex};
    changed.wait_for(lock, timeout, [&] {
      return revision != seen_revision;
    });
    return {state, revision};
  }

  channel_t &channel() {
    static channel_t instance;
    return instance;
  }

  position_t to_frame(const state_t &state, int frame_width, int frame_height, std::uint32_t seq) {
    position_t position {
      .visible = state.visible,
      .shape_id = state.shape_id,
      .seq = seq,
      .x = 0,
      .y = 0,
      .frame_width = static_cast<std::uint16_t>(frame_width),
      .frame_height = static_cast<std::uint16_t>(frame_height),
      .bitmap_scale = 1.0f,
    };
    if (state.frame_width <= 0 || state.frame_height <= 0) {
      position.visible = false;
      return position;
    }

    const auto box = video::letterbox(state.frame_width, state.frame_height, frame_width, frame_height);
    position.x = static_cast<std::int32_t>(std::lround(box.offset_x + state.x * box.scalar));
    position.y = static_cast<std::int32_t>(std::lround(box.offset_y + state.y * box.scalar));
    position.bitmap_scale = box.scalar;
    return position;
  }

  std::vector<std::string> encode_shape(const shape_t &shape, bool visible, std::size_t max_chunk) {
    std::vector<std::string> messages;
    const auto total_size = static_cast<std::uint32_t>(shape.pixels.size());

    std::uint32_t offset = 0;
    do {
      const auto chunk_size = static_cast<std::uint16_t>(std::min<std::size_t>(max_chunk, total_size - offset));
      std::string message(shape_header_size + chunk_size, '\0');
      auto *out = reinterpret_cast<std::uint8_t *>(message.data());

      std::size_t pos = 0;
      put_le(out, pos, protocol_version);
      put_le(out, pos, static_cast<std::uint8_t>(shape_flag_shape | (visible ? shape_flag_visible : 0)));
      put_le(out, pos, static_cast<std::uint16_t>(shape_header_size));
      put_le(out, pos, shape.id);
      put_le(out, pos, shape.width);
      put_le(out, pos, shape.height);
      put_le(out, pos, shape.hotspot_x);
      put_le(out, pos, shape.hotspot_y);
      put_le(out, pos, total_size);
      put_le(out, pos, offset);
      put_le(out, pos, chunk_size);
      put_le(out, pos, pixel_format_bgra_straight);
      std::copy_n(shape.pixels.data() + offset, chunk_size, out + pos);

      messages.push_back(std::move(message));
      offset += chunk_size;
    } while (offset < total_size);

    return messages;
  }

  std::array<std::uint8_t, position_message_size> encode_position(const position_t &position) {
    std::array<std::uint8_t, position_message_size> message {};
    const auto scale = std::clamp(std::lround(position.bitmap_scale * bitmap_scale_unit), 1L, 65535L);

    std::size_t pos = 0;
    put_le(message.data(), pos, protocol_version);
    put_le(message.data(), pos, static_cast<std::uint8_t>(position.visible ? position_flag_visible : 0));
    put_le(message.data(), pos, static_cast<std::uint16_t>(scale));
    put_le(message.data(), pos, position.shape_id);
    put_le(message.data(), pos, position.seq);
    put_le(message.data(), pos, position.x);
    put_le(message.data(), pos, position.y);
    put_le(message.data(), pos, position.frame_width);
    put_le(message.data(), pos, position.frame_height);
    return message;
  }
}  // namespace cursor
