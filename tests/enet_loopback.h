/**
 * @file tests/enet_loopback.h
 * @brief A connected pair of ENet hosts on the loopback interface.
 */
#pragma once

// standard includes
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// lib includes
#include <arpa/inet.h>
#include <enet/enet.h>
#include <gtest/gtest.h>
#include <netinet/in.h>

/**
 * @brief A server and a client ENet host, connected over 127.0.0.1.
 *
 * Nothing runs in the background: a host only sends, acknowledges and times out while a test services it.
 */
class enet_loopback_t {
public:
  static constexpr std::size_t channel_count = 2;  ///< Channels on the connection.
  static constexpr auto hang_guard = std::chrono::seconds(20);  ///< Longest any wait may take before the test fails.

  /**
   * @brief A packet the client received.
   */
  struct received_t {
    enet_uint8 channel;  ///< Channel it arrived on.
    std::string data;  ///< Its bytes.
  };

  enet_loopback_t() {
    enet_initialize();

    ENetAddress address {};
    auto *in = reinterpret_cast<sockaddr_in *>(&address.address);
    in->sin_family = AF_INET;
    in->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.addressLength = sizeof(sockaddr_in);
    server = enet_host_create(AF_INET, &address, 1, channel_count, 0, 0);
    EXPECT_NE(server, nullptr);
    enet_socket_get_address(server->socket, &address);

    client = enet_host_create(AF_INET, nullptr, 1, channel_count, 0, 0);
    EXPECT_NE(client, nullptr);
    client_peer = enet_host_connect(client, &address, channel_count, 0);

    run_until([this] {
      return server_peer && client_peer->state == ENET_PEER_STATE_CONNECTED;
    });
  }

  ~enet_loopback_t() {
    enet_host_destroy(client);
    enet_host_destroy(server);
  }

  enet_loopback_t(const enet_loopback_t &) = delete;
  enet_loopback_t &operator=(const enet_loopback_t &) = delete;

  /**
   * @brief Service the server once without waiting, recording what it reports.
   */
  void service_server() {
    ENetEvent event;
    while (enet_host_service(server, &event, 0) > 0) {
      record_server(event);
    }
  }

  /**
   * @brief Service the client once without waiting, keeping what it receives.
   */
  void service_client() {
    ENetEvent event;
    while (enet_host_service(client, &event, 0) > 0) {
      if (event.type == ENET_EVENT_TYPE_RECEIVE) {
        received.push_back({event.channelID, std::string {reinterpret_cast<const char *>(event.packet->data), event.packet->dataLength}});
        enet_packet_destroy(event.packet);
      }
    }
  }

  /**
   * @brief Service both hosts, and run `between` after each server service, until `done` holds.
   *
   * Fails the test if `done` does not hold within hang_guard.
   *
   * @param done Condition to wait for.
   * @param between Work to do after each server service, such as pumping a sender.
   * @param client_runs `false` to leave the client silent, so it neither receives nor acknowledges.
   * @return Whether `done` held.
   */
  bool run_until(const std::function<bool()> &done, const std::function<void()> &between = {}, bool client_runs = true) {
    const auto deadline = std::chrono::steady_clock::now() + hang_guard;
    while (!done()) {
      if (std::chrono::steady_clock::now() > deadline) {
        ADD_FAILURE() << "ENet loopback wait exceeded the hang guard";
        return false;
      }
      service_server();
      if (between) {
        between();
      }
      enet_host_flush(server);
      if (client_runs) {
        service_client();
      }
      // Block briefly on the server socket so a quiet link does not spin.
      enet_uint32 condition = ENET_SOCKET_WAIT_RECEIVE;
      enet_socket_wait(server->socket, &condition, 1);
    }
    return true;
  }

  ENetHost *server = nullptr;  ///< Server host.
  ENetHost *client = nullptr;  ///< Client host.
  ENetPeer *server_peer = nullptr;  ///< The client as the server sees it, once connected.
  ENetPeer *client_peer = nullptr;  ///< The server as the client sees it.
  std::vector<received_t> received;  ///< Packets the client received, in arrival order.
  std::vector<ENetEventType> server_events;  ///< Connect and disconnect events the server reported.

private:
  void record_server(const ENetEvent &event) {
    if (event.type == ENET_EVENT_TYPE_CONNECT) {
      server_peer = event.peer;
    } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
      enet_packet_destroy(event.packet);
    }
    if (event.type != ENET_EVENT_TYPE_RECEIVE) {
      server_events.push_back(event.type);
    }
  }
};
