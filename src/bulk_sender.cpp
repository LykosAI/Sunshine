/**
 * @file src/bulk_sender.cpp
 * @brief Definitions for pacing large reliable control-stream messages.
 */
// standard includes
#include <algorithm>

// local includes
#include "bulk_sender.h"

namespace bulk {
  namespace {
    using held_t = std::shared_ptr<std::size_t>;

    // ENet frees a reliable packet once every fragment is acknowledged, or when the peer is reset.
    void ENET_CALLBACK release(ENetPacket *packet) {
      auto *held = static_cast<held_t *>(packet->userData);
      **held -= packet->dataLength;
      delete held;
    }
  }  // namespace

  std::size_t budget(const ENetPeer &peer) {
    // The same effective window ENet checks before sending a reliable command.
    const std::size_t window = static_cast<std::size_t>(peer.packetThrottle) * peer.windowSize / ENET_PEER_PACKET_THROTTLE_SCALE;
    // The quarter left over keeps room for small messages through a few throttle steps.
    return std::max<std::size_t>(window - window / 4, peer.mtu);
  }

  sender_t::sender_t():
      _in_flight {std::make_shared<std::size_t>(0)} {
  }

  void sender_t::push(message_t message) {
    _queued_bytes += message.payload.size();
    _queue.push_back(std::move(message));
  }

  int sender_t::pump(ENetPeer *peer, const encode_t &encode) {
    const auto limit = budget(*peer);
    while (!_queue.empty()) {
      const auto &message = _queue.front();
      if (*_in_flight != 0 && *_in_flight + message.payload.size() > limit) {
        return 0;
      }

      const auto wire = encode(message);
      auto *packet = wire.empty() ? nullptr : enet_packet_create(wire.data(), wire.size(), ENET_PACKET_FLAG_RELIABLE);
      if (!packet) {
        clear();
        return -1;
      }
      *_in_flight += packet->dataLength;
      packet->userData = new held_t {_in_flight};
      packet->freeCallback = release;
      if (enet_peer_send(peer, message.channel, packet)) {
        enet_packet_destroy(packet);
        clear();
        return -1;
      }

      _queued_bytes -= message.payload.size();
      _queue.pop_front();
    }
    return 0;
  }

  void sender_t::clear() {
    _queue.clear();
    _queued_bytes = 0;
  }

  std::size_t sender_t::in_flight() const {
    return *_in_flight;
  }

  std::size_t sender_t::queued_bytes() const {
    return _queued_bytes;
  }

  std::size_t sender_t::queued_messages() const {
    return _queue.size();
  }
}  // namespace bulk
