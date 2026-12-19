#pragma once

#include <cstddef>
#include <cstdint>

#include "can/CanError.hpp"
#include "can/CanFrame.hpp"
#include "can/ICanDriver.hpp"
#include "can/ICanMutex.hpp"
#include "can/IClock.hpp"
#include "can_gen/CanMessageId.hpp"
#include "can_gen/CanModule.hpp"
#include "can_gen/CanMessageTraits.hpp"
#include "can_gen/CanStateCache.hpp"
#include "can_gen/CanStateCacheUpdate.hpp"
#include "can_gen/CanRegistry.hpp"

/**
 * @brief Called for every received frame that passed the RX filter and was
 *        decoded into the state cache.
 *
 * Runs in the context of the task that calls receiveAnyAndUpdate() (the RX
 * task), after the cache has been updated and with no CAN lock held. It is not
 * an ISR, so it may use mutexes and the ecudata setters, but keep it short:
 * the next frame is not read until it returns.
 */
using CanRxCallback = void (*)(const CanFrame& frame, void* userCtx);


/**
 * @brief High-level CAN interface.
 *
 * Provides:
 * - validated raw frame send/receive
 * - typed message send/receive using generated message traits
 * - thread-safe access to CanStateCache via snapshot()
 *
 * Thread safety model:
 *   CanInterface owns the cache and protects it via an injected ICanMutex.
 *   The RX task calls receiveAnyAndUpdate() which holds the mutex only
 *   during the cache write. All other tasks call snapshot() to get a
 *   consistent point-in-time copy, then work on that copy freely.
 *
 * Platform independence:
 *   The mutex implementation is injected at construction (e.g. FreeRtosMutex).
 *   CanInterface itself has no RTOS dependency.
 */
class CanInterface {
public:
    /**
     * @param driver   Platform-specific CAN driver (e.g. TwaiDriver).
     * @param mutex    Platform-specific mutex (e.g. FreeRtosMutex).
     * @param module   The CAN module identity of this node.
     * @param clock    Platform-specific monotonic clock (e.g. EspClock).
     */
    CanInterface(ICanDriver& driver, ICanMutex& mutex, IClock& clock, CanModule module);

    /**
     * @brief Sends a validated raw CAN frame for a specific message ID.
     *
     * @return CanError::Ok on success, or a specific error code indicating
     *         why the send was rejected.
     */
    CanError sendRaw(CanMessageId msg, const CanFrame& frame);

    /**
     * @brief Receives a raw CAN frame from the driver.
     */
    bool receiveRaw(CanFrame& frame, uint32_t timeoutMs);

    /**
     * @brief Receives any CAN frame and updates the internal state cache.
     *
     * Decodes the received frame and writes it into the internal cache
     * under mutex protection. Intended to be called from the RX task only.
     */
    bool receiveAnyAndUpdate(uint32_t timeoutMs);

    /**
     * @brief Returns a consistent point-in-time copy of the state cache.
     *
     * Acquires the mutex, copies the entire cache, and releases immediately.
     * The returned copy is safe to read from any task without holding any lock.
     *
     * @return A value copy of the cache at this instant.
     */
    CanStateCache snapshot() const;

    /**
     * @brief Only accept the listed messages; every other received frame is dropped.
     *
     * Dropped frames are not decoded, do not touch the state cache and do not
     * trigger the RX callback. receiveAnyAndUpdate() and receiveRaw() return
     * false for them. Frames that are not in the DBC registry are also dropped.
     * Messages missing from the registry are ignored. count == 0 clears the filter.
     * Safe to call at any time (takes the CAN mutex).
     */
    void setRxFilter(const CanMessageId* msgs, std::size_t count);

    /// Accept all frames again.
    void clearRxFilter();

    /**
     * @brief Registers a function to run on every accepted, decoded frame.
     *
     * Pass nullptr to remove it. Only one callback is held; a second call
     * replaces the first. See CanRxCallback for the calling context.
     */
    void setRxCallback(CanRxCallback cb, void* userCtx = nullptr);

    /**
     * @brief Sends a typed CAN message.
     *
     * Uses the generated traits for the message type to encode the message,
     * resolve the correct message ID, and transmit the frame.
     *
     * @return CanError::Ok on success, or a specific error code on failure.
     */
    template <typename T>
    CanError send(const T& msg) {
        CanFrame frame{};
        if (!CanMessageTraits<T>::encode(msg, frame)) {
            return CanError::InvalidFrame;
        }
        return sendRaw(CanMessageTraits<T>::id, frame);
    }

private:
    // Caller must hold mutex_.
    bool frameAcceptedLocked(const CanFrame& frame) const;

    ICanDriver&   driver_;
    ICanMutex&    mutex_;
    IClock&     clock_;
    CanModule     thisModule_;
    CanStateCache cache_;

    bool          filterActive_ = false;
    bool          accept_[kMessageRegistrySize] = {};   // indexed like kMessageRegistry
    CanRxCallback rxCallback_ = nullptr;
    void*         rxCallbackCtx_ = nullptr;
};