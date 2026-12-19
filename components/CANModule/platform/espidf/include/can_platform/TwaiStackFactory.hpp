#pragma once

#include "can/CanStackConfig.hpp"
#include "can_platform/TwaiDriver.hpp"

class CanStack;

/**
 * @brief Creates an ESP-IDF TWAI-backed CAN stack from generic config.
 *
 * If config.rxFilter is not empty, a hardware acceptance filter is programmed
 * into the TWAI controller (before the node is enabled) and the exact software
 * filter is installed on the CanInterface. See "RX filtering" in the README.
 */
CanStack createEspTwaiStack(const CanStackConfig& config);

/**
 * @brief The stack's driver as a TwaiDriver (bus-health counters etc.).
 * @return nullptr if the stack is invalid or not an EspTwai stack.
 */
TwaiDriver* getTwaiDriver(CanStack& stack);

/**
 * @brief The underlying ESP-IDF TWAI node handle, for direct esp_twai.h calls
 *        such as twai_node_get_info().
 * @return nullptr if the stack is invalid or not an EspTwai stack.
 */
twai_node_handle_t getTwaiNode(CanStack& stack);
