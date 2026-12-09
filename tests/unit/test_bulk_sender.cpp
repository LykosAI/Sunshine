/**
 * @file tests/unit/test_bulk_sender.cpp
 * @brief Test src/bulk_sender.*
 */
// standard includes
#include <algorithm>
#include <cstring>

// test includes
#include "../enet_loopback.h"
#include "../tests_common.h"

// local includes
#include <src/bulk_sender.h>

namespace {
  constexpr enet_uint8 bulk_channel = 1;
  constexpr enet_uint8 control_channel = 0;
  constexpr std::size_t shape_messages = 128;  ///< A 512x512 BGRA cursor in bulk::max_message chunks.

  /// Queue `count` full-size messages whose first byte is their index.
  void push_messages(bulk::sender_t &sender, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
      std::string payload(bulk::max_message, static_cast<char>(i));
      sender.push({.type = 0x5509, .channel = bulk_channel, .payload = std::move(payload)});
    }
  }

  std::string_view as_wire(const bulk::message_t &message) {
    return message.payload;
  }
}  // namespace

TEST(BulkSenderTest, KeepsWhatEnetHoldsWithinBudgetUntilEverythingArrivesInOrder) {
  enet_loopback_t link;
  bulk::sender_t sender;
  push_messages(sender, shape_messages);

  const auto budget = bulk::budget(*link.server_peer);
  std::size_t most_held = 0;
  std::size_t pumps_with_work = 0;
  const auto pump = [&] {
    if (sender.queued_messages() != 0) {
      ++pumps_with_work;
    }
    ASSERT_EQ(sender.pump(link.server_peer, as_wire), 0);
    most_held = std::max(most_held, sender.in_flight());
  };

  pump();
  EXPECT_GT(sender.queued_messages(), 0u) << "a 1 MiB shape must not reach ENet in one go";

  link.run_until(
    [&] {
      return sender.queued_messages() == 0 && sender.in_flight() == 0;
    },
    pump
  );

  EXPECT_LE(most_held, std::max(budget, bulk::max_message + 64));
  EXPECT_GT(pumps_with_work, 1u);
  ASSERT_EQ(link.received.size(), shape_messages);
  for (std::size_t i = 0; i < shape_messages; ++i) {
    ASSERT_EQ(link.received[i].data.size(), bulk::max_message);
    EXPECT_EQ(static_cast<unsigned char>(link.received[i].data[0]), static_cast<unsigned char>(i));
  }
}

TEST(BulkSenderTest, SmallReliableMessageOvertakesQueuedBulkData) {
  enet_loopback_t link;
  bulk::sender_t sender;
  push_messages(sender, shape_messages);
  ASSERT_EQ(sender.pump(link.server_peer, as_wire), 0);

  const std::string small = "idr request";
  auto *packet = enet_packet_create(small.data(), small.size(), ENET_PACKET_FLAG_RELIABLE);
  ASSERT_EQ(enet_peer_send(link.server_peer, control_channel, packet), 0);

  const auto small_arrived = [&] {
    return std::ranges::any_of(link.received, [&](const auto &packet) {
      return packet.channel == control_channel;
    });
  };
  link.run_until(small_arrived, [&] {
    sender.pump(link.server_peer, as_wire);
  });

  std::size_t bulk_bytes_first = 0;
  for (const auto &packet : link.received) {
    if (packet.channel == control_channel) {
      break;
    }
    bulk_bytes_first += packet.data.size();
  }
  EXPECT_LE(bulk_bytes_first, std::max(bulk::budget(*link.server_peer), bulk::max_message) + bulk::max_message);
}
