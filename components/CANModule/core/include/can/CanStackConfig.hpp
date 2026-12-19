#pragma once

#include <cstddef>
#include <cstdint>

#include "can/CanPlatform.hpp"
#include "can_gen/CanMessageId.hpp"
#include "can_gen/CanModule.hpp"

/**
 * @brief ESP-IDF TWAI-specific options.
 *
 * These use plain integer types so the config stays portable and
 * does not pull ESP-IDF hardware types into core headers.
 */
struct EspTwaiOptions {
    uint32_t txQueueDepth = 5;

    /// -1: retransmit until sent (standard CAN). Any other value makes the
    /// ESP32-S3 send single-shot: no retry after a bus error or lost
    /// arbitration, so frames that collide with a lower ID are dropped.
    int8_t failRetryCount = -1;

    int busOffIndicatorPin = -1;
    int quantaClockOutPin = -1;

    int intrPriority = 0;

    // Misc flags — map directly to twai_onchip_node_config_t::flags
    bool enableSelfTest   = false; ///< TX does not require acknowledgment
    bool enableLoopback   = false; ///< Controller receives its own frames
    bool enableListenOnly = false; ///< No TX or ACK, monitor only
    bool noReceiveRtr     = false; ///< Don't receive remote frames
};

/**
 * @brief Whitelist of messages this node wants to receive.
 *
 * An empty filter (count == 0) accepts every frame. Once at least one message
 * is added, any frame that does not match a listed message (by CAN ID and
 * frame type) is dropped, including frames that are not in the DBC at all.
 */
struct CanRxFilter {
    static constexpr std::size_t kMaxEntries = 64;

    CanMessageId ids[kMaxEntries] = {};
    std::size_t count = 0;

    /// @return false if the filter is full.
    bool add(CanMessageId msg) {
        if (count >= kMaxEntries) {
            return false;
        }
        ids[count++] = msg;
        return true;
    }
};

/**
 * @brief Configuration used to construct a CAN stack.
 * 
 * This is a hardware-agnostic configuration struct that can be 
 * used to create a CAN stack on any supported platform.
 */
struct CanStackConfig {
    CanPlatform platform = CanPlatform::EspTwai;
    CanModule module = CanModule::MODULE_UNKNOWN;

    int txPin = -1;
    int rxPin = -1;

    uint32_t bitrate = 500000;
    uint32_t rxQueueDepth = 32;

    /// Receive whitelist, applied at stack creation. Empty = accept everything.
    CanRxFilter rxFilter{};

    EspTwaiOptions espidf{};
};