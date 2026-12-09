/**
 * @file src/bulk_sender.h
 * @brief Declarations for pacing large reliable control-stream messages.
 */
#pragma once

// standard includes
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

// lib includes
#include <enet/enet.h>

namespace bulk {
  /// Most payload bytes a producer should put in one message. A small reliable message sent after a bulk
  /// message waits behind at most this much bulk data once the window is full.
  constexpr std::size_t max_message = 8 * 1024;

  /**
   * @brief One control message waiting for room in the peer's reliable window.
   */
  struct message_t {
    std::uint16_t type;  ///< Control message type.
    enet_uint8 channel;  ///< ENet channel.
    std::string payload;  ///< Payload after the control header.
  };

  /**
   * @brief Bytes of a peer's reliable window that bulk messages may occupy: three quarters, at least one MTU.
   *
   * @param peer Connected peer.
   * @return Byte budget for bulk data held by ENet.
   */
  std::size_t budget(const ENetPeer &peer);

  /**
   * @brief Queues large reliable messages for one peer and hands them to ENet as earlier ones are acknowledged.
   *
   * ENet sends the reliable commands of every channel from one queue and stops at the first one that does not
   * fit the peer's window, so bulk data handed to ENet at once delays every reliable message sent after it.
   * A message pushed here reaches ENet only while the bulk bytes ENet holds for this sender, sent or not,
   * stay within budget(). Small messages bypass the queue and go to ENet directly.
   *
   * Not thread safe: callers serialise it with the ENet host it sends on.
   */
  class sender_t {
  public:
    /**
     * @brief Frames (and encrypts) a message for the wire; an empty view means it could not be encoded.
     *
     * The view must stay valid until the next call.
     */
    using encode_t = std::function<std::string_view(const message_t &)>;

    sender_t();

    /**
     * @brief Queue a message behind the ones already queued.
     *
     * @param message Message to send reliably.
     */
    void push(message_t message);

    /**
     * @brief Hand queued messages to ENet while they fit in the peer's budget.
     *
     * The first message goes out whenever nothing is held, however large it is.
     *
     * @param peer Peer to send to.
     * @param encode Wire encoding applied as each message is handed to ENet.
     * @return 0, or -1 when a message could not be encoded or sent; the queue is cleared.
     */
    int pump(ENetPeer *peer, const encode_t &encode);

    /**
     * @brief Drop every queued message. Messages already handed to ENet stay there.
     */
    void clear();

    /**
     * @brief Wire bytes handed to ENet and not yet acknowledged, or released by a peer reset.
     *
     * @return Byte count.
     */
    std::size_t in_flight() const;

    /**
     * @brief Payload bytes still queued here.
     *
     * @return Byte count.
     */
    std::size_t queued_bytes() const;

    /**
     * @brief Messages still queued here.
     *
     * @return Message count.
     */
    std::size_t queued_messages() const;

  private:
    std::deque<message_t> _queue;
    std::size_t _queued_bytes = 0;
    // Shared with the free callback of every packet in flight, which may outlive this sender.
    std::shared_ptr<std::size_t> _in_flight;
  };
}  // namespace bulk
