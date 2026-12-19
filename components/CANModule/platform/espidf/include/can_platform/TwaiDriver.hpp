#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "can/ICanDriver.hpp"

extern "C" {
#include "esp_twai.h"
#include "esp_twai_onchip.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
}

/**
 * @brief ESP-IDF TWAI implementation of the portable CAN driver interface.
 *
 * TX:
 *   transmit() is safe to call from any task. A driver-owned lock (separate
 *   from the state-cache mutex) keeps one frame in flight at a time, so
 *   concurrent senders wait for each other. The frame and its buffer are
 *   driver members because ESP-IDF keeps a pointer to them until it's done.
 *
 *   transmit() returns true only when the hardware reports the frame was
 *   sent and ACKed. txTimeoutMs bounds the whole call: waiting for the lock
 *   plus waiting for TX done. A frame that times out stays in flight until
 *   ESP-IDF finishes with it; until then transmit() returns false at once.
 *   While the node is bus-off or disabled, transmit() also returns false at
 *   once, without calling ESP-IDF.
 *
 *   ESP-IDF has no way to cancel a frame. With failRetryCount = -1, a node
 *   alone on the bus keeps retrying one frame until another node ACKs it.
 *
 * Bus-off recovery:
 *   The on_state_change callback counts the bus-off and queues recovery on
 *   the FreeRTOS timer task, which calls twai_node_recover() and logs the
 *   event. twai_node_recover() isn't ISR-safe, so it can't run in the
 *   callback. Recovery runs once no task above
 *   CONFIG_FREERTOS_TIMER_TASK_PRIORITY (default 1) is ready to run.
 *   Use getBusOffCount() and getRecoveryFailCount() to monitor bus health.
 *
 * Interrupt context:
 *   The TWAI callbacks run in the interrupt. They don't log or block, and
 *   they're placed in IRAM. Set CONFIG_TWAI_ISR_CACHE_SAFE=y in sdkconfig:
 *   without it the TWAI interrupt is held off during flash writes (NVS, OTA,
 *   flash logging), and frames that overflow the controller's RX FIFO in
 *   that time are discarded without being counted.
 */
class TwaiDriver : public ICanDriver {
public:
    /**
     * @param nodeHandle    TWAI node handle from twai_node_create().
     * @param rxQueueDepth  Depth of the RX frame queue (default: 16).
     * @param txTimeoutMs   Max time transmit() blocks, in ms (default: 50).
     */
    explicit TwaiDriver(twai_node_handle_t nodeHandle,
                        size_t rxQueueDepth = 16,
                        uint32_t txTimeoutMs = 50);
    ~TwaiDriver();

    /**
     * @brief Registers TWAI callbacks and prepares the driver for use.
     *
     * Must be called before twai_node_enable().
     *
     * @return true if initialization succeeded, false otherwise.
     */
    bool init();

    bool transmit(const CanFrame& frame) override;
    bool receive(CanFrame& frame, uint32_t timeoutMs) override;

    /**
     * @brief Number of frames dropped due to RX queue overflow.
     */
    uint32_t getDroppedCount() const;

    /**
     * @brief Number of RX errors from TWAI (failed frame extraction).
     */
    uint32_t getErrorCount() const;

    /**
     * @brief Number of times the node has entered bus-off state.
     *
     * A non-zero value indicates CAN bus health issues. Monitor this
     * from your application for fault logging and diagnostics.
     * The driver attempts automatic recovery on bus-off.
     */
    uint32_t getBusOffCount() const;

    /**
     * @brief Number of bus-off recoveries that couldn't be started.
     *
     * Counts a full timer-task queue and errors from twai_node_recover().
     * A non-zero value means the node may still be bus-off.
     */
    uint32_t getRecoveryFailCount() const;

    /**
     * @brief Number of transmit() calls that returned false.
     *
     * Covers frames not ACKed, bus errors, frames dropped at bus-off,
     * timeouts, and calls rejected because the node was bus-off or the
     * previous frame was still in flight.
     */
    uint32_t getTxFailCount() const;

private:
    static bool onRxDone(twai_node_handle_t handle,
                         const twai_rx_done_event_data_t* eventData,
                         void* userCtx);

    static bool onTxDone(twai_node_handle_t handle,
                         const twai_tx_done_event_data_t* eventData,
                         void* userCtx);

    static bool onStateChange(twai_node_handle_t handle,
                              const twai_state_change_event_data_t* eventData,
                              void* userCtx);

    // Runs on the FreeRTOS timer task, queued by onStateChange().
    static void recoverFromBusOff(void* driver, uint32_t unused);

    // ISR only: report the in-flight frame finished and wake transmit().
    void finishTxFromIsr(bool success, BaseType_t* higherPriorityTaskWoken);

    twai_node_handle_t    nodeHandle_;
    QueueHandle_t         rxQueue_;
    SemaphoreHandle_t     txLock_;      // serializes transmit()
    SemaphoreHandle_t     txDoneSem_;
    uint32_t              txTimeoutMs_;

    // In-flight TX frame. ESP-IDF holds a pointer to these until TX done,
    // so they're only rewritten while txInFlight_ is false.
    twai_frame_t          txFrame_{};
    uint8_t               txBuffer_[8]{};
    std::atomic<bool>     txInFlight_{false};
    std::atomic<bool>     txSuccess_{false};
    std::atomic<uint32_t> txSeq_{0};       // sequence number of the frame in flight
    std::atomic<uint32_t> txDoneSeq_{0};   // sequence number of the last finished frame
    std::atomic<uint32_t> txFailCount_{0};

    std::atomic<uint32_t> rxDroppedCount_{0};
    std::atomic<uint32_t> rxErrorCount_{0};
    std::atomic<uint32_t> busOffCount_{0};
    std::atomic<uint32_t> recoveryFailCount_{0};
    std::atomic<uint32_t> pendingRecoveries_{0};  // queued recoverFromBusOff() calls
};