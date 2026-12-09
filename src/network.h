/**
 * @file src/network.h
 * @brief Declarations for networking related functions.
 */
#pragma once

// standard includes
#include <string>
#include <tuple>
#include <utility>

// lib includes
#include <boost/asio.hpp>
#include <enet/enet.h>

// local includes
#include "utility.h"

namespace net {
  /**
   * @brief Destroy an ENet host allocated by host_create().
   *
   * @param host Host name or address to resolve.
   */
  void free_host(ENetHost *host);

  /**
   * @brief Map a specified port based on the base port.
   * @param port The port to map as a difference from the base port.
   * @return The mapped port number.
   * @examples
   * std::uint16_t mapped_port = net::map_port(1);
   * @examples_end
   * @todo Ensure port is not already in use by another application.
   */
  std::uint16_t map_port(int port);

  /**
   * @brief Owning ENet host pointer released with `enet_host_destroy`.
   */
  using host_t = util::safe_ptr<ENetHost, free_host>;
  /**
   * @brief Raw ENet peer handle owned by an ENet host.
   */
  using peer_t = ENetPeer *;
  /**
   * @brief Owning ENet packet pointer released with `enet_packet_destroy`.
   */
  using packet_t = util::safe_ptr<ENetPacket, enet_packet_destroy>;

  /**
   * @brief An ENet peer's link state at one moment, for diagnostics.
   *
   * Times are ENet times (`enet_time_get()`, milliseconds).
   */
  struct peer_stats_t {
    enet_uint32 sampled_at = 0;  ///< When the sample was taken.
    enet_uint32 round_trip_time = 0;  ///< Mean round-trip time of reliable commands.
    enet_uint32 round_trip_time_variance = 0;  ///< Mean deviation of the round-trip time.
    enet_uint32 last_receive_time = 0;  ///< When anything last arrived from the peer; 0 if nothing has.
    enet_uint32 unacknowledged_since = 0;  ///< Send time of the oldest reliable command whose ack is overdue; 0 if none is.
    enet_uint32 reliable_in_transit = 0;  ///< Reliable bytes sent and not yet acknowledged.
    enet_uint32 packets_lost = 0;  ///< Reliable commands resent in the current loss period.
    enet_uint32 packet_loss = 0;  ///< Mean reliable loss, out of `ENET_PEER_PACKET_LOSS_SCALE`.
    enet_uint32 packet_throttle = 0;  ///< Share of the window in use, out of `ENET_PEER_PACKET_THROTTLE_SCALE`.
    enet_uint32 window_size = 0;  ///< Reliable window before the throttle, in bytes.
    enet_uint32 mtu = 0;  ///< Largest datagram ENet sends to the peer.
    enet_uint32 timeout_minimum = 0;  ///< How long an overdue ack may stay missing before ENet drops the peer.

    /**
     * @brief Read the peer's state.
     *
     * @param peer Peer to read.
     * @param now Current ENet time.
     * @return The sample.
     */
    static peer_stats_t sample(const ENetPeer &peer, enet_uint32 now);

    /**
     * @brief Whether an ack had been overdue for the peer's minimum timeout by `now`.
     *
     * A disconnect that ENet reports for a peer sampled just before is its own timeout when this holds.
     *
     * @param now Current ENet time.
     * @return `true` if ENet's timeout had expired.
     */
    bool timed_out(enet_uint32 now) const;

    /**
     * @brief Describe the sample on one log line, with ages measured to `now`.
     *
     * @param now Current ENet time.
     * @return Human-readable description.
     */
    std::string to_string(enet_uint32 now) const;
  };

  /**
   * @brief Enumerates supported net options.
   */
  enum net_e : int {
    PC,  ///< PC
    LAN,  ///< LAN
    WAN  ///< WAN
  };

  /**
   * @brief Enumerates supported af options.
   */
  enum af_e : int {
    IPV4,  ///< IPv4 only
    BOTH  ///< IPv4 and IPv6
  };

  /**
   * @brief Convert configuration text to a network enum value.
   *
   * @param view Boost.Log record view being formatted.
   * @return Value converted from enum string.
   */
  net_e from_enum_string(const std::string_view &view);
  /**
   * @brief Convert a network enum value to configuration text.
   *
   * @param net Network scope to convert or format.
   * @return Value converted to enum string.
   */
  std::string_view to_enum_string(net_e net);

  /**
   * @brief Convert a Boost address family to Sunshine network enum value.
   *
   * @param view Boost.Log record view being formatted.
   * @return Value converted from address.
   */
  net_e from_address(const std::string_view &view);

  /**
   * @brief Create an ENet host with the requested address family.
   *
   * @param af Address family used for socket creation or binding.
   * @param addr Network address to bind, parse, or format.
   * @param port TCP or UDP port number.
   * @return ENet host bound to the requested address and port, or an empty handle on failure.
   */
  host_t host_create(af_e af, ENetAddress &addr, std::uint16_t port);

  /**
   * @brief Convert a config address-family string to the matching enum.
   * @param view The config option value.
   * @return Address-family enum represented by the string.
   */
  af_e af_from_enum_string(const std::string_view &view);

  /**
   * @brief Get the effective address family for listening sockets.
   * @details An IPv4 bind address narrows dual-stack mode to IPv4 so the socket protocol matches the bind endpoint.
   * @param af Configured address family.
   * @return IPv4 for a valid IPv4 bind address in dual-stack mode, or `af` otherwise.
   */
  af_e get_effective_address_family(af_e af);

  /**
   * @brief Get the wildcard binding address for a given address family.
   * @param af Address family.
   * @return Normalized address.
   */
  std::string_view af_to_any_address_string(af_e af);

  /**
   * @brief Get the binding address to use based on config.
   * @param af Address family.
   * @return The configured bind address or wildcard if not configured.
   */
  std::string get_bind_address(af_e af);

  /**
   * @brief Get the configured bind address formatted as a URL host.
   * @details IPv6 addresses are enclosed in brackets. An empty bind address is represented as `localhost`.
   * @return URL host for links to services bound by Sunshine.
   */
  std::string get_bind_address_url_host();

  /**
   * @brief Convert an address to a normalized form.
   * @details Normalization converts IPv4-mapped IPv6 addresses into IPv4 addresses.
   * @param address The address to normalize.
   * @return Normalized address.
   */
  boost::asio::ip::address normalize_address(boost::asio::ip::address address);

  /**
   * @brief Get the given address in normalized string form.
   * @details Normalization converts IPv4-mapped IPv6 addresses into IPv4 addresses.
   * @param address The address to normalize.
   * @return Normalized address in string form.
   */
  std::string addr_to_normalized_string(boost::asio::ip::address address);

  /**
   * @brief Get the given address in a normalized form for the host portion of a URL.
   * @details Normalization converts IPv4-mapped IPv6 addresses into IPv4 addresses.
   * @param address The address to normalize and escape.
   * @return Normalized address in URL-escaped string.
   */
  std::string addr_to_url_escaped_string(boost::asio::ip::address address);

  /**
   * @brief Get the encryption mode for the given remote endpoint address.
   * @param address The address used to look up the desired encryption mode.
   * @return The WAN or LAN encryption mode, based on the provided address.
   */
  int encryption_mode_for_address(boost::asio::ip::address address);

  /**
   * @brief Returns a string for use as the instance name for mDNS.
   * @param hostname The hostname to use for instance name generation.
   * @return Hostname-based instance name or "Sunshine" if hostname is invalid.
   */
  std::string mdns_instance_name(const std::string_view &hostname);
}  // namespace net
