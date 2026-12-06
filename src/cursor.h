/**
 * @file src/cursor.h
 * @brief Declarations for the host cursor channel and its control-stream messages.
 *
 * The wire format is specified in docs/cursor-protocol.md.
 */
#pragma once

// standard includes
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cursor {
  constexpr std::size_t shape_header_size = 28;  ///< Size of the 0x5509 shape header.
  constexpr std::size_t max_shape_chunk = 60000;  ///< Most pixel bytes in one 0x5509 message.
  constexpr std::size_t position_message_size = 24;  ///< Size of a 0x5700 position message.
  constexpr std::size_t max_shapes = 256;  ///< Shapes kept for deduplication; older ones get a new id if seen again.

  /**
   * @brief A cursor bitmap in the capture's pixels.
   */
  struct shape_t {
    std::uint32_t id;  ///< Identifier, assigned by channel_t::add_shape(); never reused.
    std::uint16_t width;  ///< Width in pixels.
    std::uint16_t height;  ///< Height in pixels.
    std::int16_t hotspot_x;  ///< Hotspot column; the pixel at the pointer position.
    std::int16_t hotspot_y;  ///< Hotspot row.
    std::vector<std::uint8_t> pixels;  ///< width * height pixels, top row first: B, G, R, A bytes, straight alpha.
  };

  /**
   * @brief Byte offset of each channel within a 4-byte pixel.
   */
  struct pixel_layout_t {
    std::uint8_t r;  ///< Offset of red.
    std::uint8_t g;  ///< Offset of green.
    std::uint8_t b;  ///< Offset of blue.
    std::uint8_t a;  ///< Offset of alpha.
  };

  /**
   * @brief Convert premultiplied-alpha pixels to shape_t's format (BGRA, straight alpha).
   *
   * @param pixels First row of the source bitmap.
   * @param width Width in pixels.
   * @param height Height in pixels.
   * @param stride Bytes from one source row to the next.
   * @param layout Channel order of the source pixels.
   * @return width * height BGRA pixels with straight alpha.
   */
  std::vector<std::uint8_t> unpremultiply_to_bgra(const std::uint8_t *pixels, int width, int height, int stride, pixel_layout_t layout);

  /**
   * @brief The cursor as the capture backend sees it, in the captured frame's pixels.
   */
  struct state_t {
    bool visible = false;  ///< False when the cursor is hidden or outside the captured output.
    std::uint32_t shape_id = 0;  ///< Current shape, or 0 when none is known.
    int x = 0;  ///< Hotspot column in capture pixels.
    int y = 0;  ///< Hotspot row in capture pixels.
    int frame_width = 0;  ///< Width of the captured frame that x refers to.
    int frame_height = 0;  ///< Height of the captured frame that y refers to.

    /**
     * @brief Compare two states field by field.
     *
     * @param other State to compare against.
     * @return True when every field matches.
     */
    bool operator==(const state_t &other) const = default;
  };

  /**
   * @brief A state together with its revision in the channel.
   */
  struct snapshot_t {
    state_t state;  ///< Cursor state at this revision.
    std::uint64_t revision;  ///< Increments on every published change.
  };

  /**
   * @brief Latest cursor state and shapes from the capture backend, for the stream's cursor sender.
   *
   * Thread-safe: the capture backend publishes, the sender waits and reads.
   */
  class channel_t {
  public:
    /**
     * @brief Register a shape, reusing the id of an identical shape that was seen before.
     *
     * @param width Width in pixels.
     * @param height Height in pixels.
     * @param hotspot_x Hotspot column.
     * @param hotspot_y Hotspot row.
     * @param pixels width * height BGRA pixels with straight alpha.
     * @return The shape's id.
     */
    std::uint32_t add_shape(std::uint16_t width, std::uint16_t height, std::int16_t hotspot_x, std::int16_t hotspot_y, std::vector<std::uint8_t> pixels);

    /**
     * @brief Look up a shape by id.
     *
     * @param id Shape id from add_shape().
     * @return The shape, or nullptr when it is unknown or was evicted.
     */
    std::shared_ptr<const shape_t> shape(std::uint32_t id) const;

    /**
     * @brief Publish the cursor's current state; a state equal to the last one is ignored.
     *
     * @param state New state.
     */
    void publish(const state_t &state);

    /**
     * @brief Wait until the state moves past a revision.
     *
     * @param revision Revision the caller has already seen.
     * @param timeout Longest time to wait.
     * @return The current state, which still has `revision` if the wait timed out.
     */
    snapshot_t wait(std::uint64_t revision, std::chrono::milliseconds timeout) const;

  private:
    /**
     * @brief A stored shape and the hash of its content.
     */
    struct entry_t {
      std::size_t hash;  ///< Hash over size, hotspot and pixels.
      std::shared_ptr<const shape_t> shape;  ///< The shape.
    };

    mutable std::mutex mutex;
    mutable std::condition_variable changed;
    state_t state;
    std::uint64_t revision = 0;
    std::uint32_t next_id = 1;
    std::vector<entry_t> shapes;
  };

  /**
   * @brief The process-wide cursor channel; all capture shares one display.
   *
   * @return The channel.
   */
  channel_t &channel();

  /**
   * @brief A cursor position mapped into one session's encoded frame.
   */
  struct position_t {
    bool visible;  ///< False when the cursor is hidden or outside the captured output.
    std::uint32_t shape_id;  ///< Current shape, or 0 when none is known.
    std::uint32_t seq;  ///< Per-session sequence number; clients drop older updates.
    std::int32_t x;  ///< Hotspot column in encoded-frame pixels.
    std::int32_t y;  ///< Hotspot row in encoded-frame pixels.
    std::uint16_t frame_width;  ///< Encoded frame width.
    std::uint16_t frame_height;  ///< Encoded frame height.
    float bitmap_scale;  ///< Encoded-frame pixels per shape pixel.
  };

  /**
   * @brief Map a capture-space state into an encoded frame, including its letterbox.
   *
   * @param state Cursor state in capture pixels.
   * @param frame_width Encoded frame width.
   * @param frame_height Encoded frame height.
   * @param seq Sequence number for the message.
   * @return The position in encoded-frame pixels.
   */
  position_t to_frame(const state_t &state, int frame_width, int frame_height, std::uint32_t seq);

  /**
   * @brief Encode the payloads of the 0x5509 messages that carry a shape.
   *
   * @param shape Shape to send.
   * @param visible Whether the cursor is visible, for the header's visible flag.
   * @param max_chunk Most pixel bytes per message.
   * @return One payload per message, in send order.
   */
  std::vector<std::string> encode_shape(const shape_t &shape, bool visible, std::size_t max_chunk = max_shape_chunk);

  /**
   * @brief Encode the payload of a 0x5700 position message.
   *
   * @param position Position to send.
   * @return The payload.
   */
  std::array<std::uint8_t, position_message_size> encode_position(const position_t &position);
}  // namespace cursor
