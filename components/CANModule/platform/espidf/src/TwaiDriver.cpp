#include "can_platform/TwaiDriver.hpp"

#include <atomic>
#include <cstring>

extern "C" {
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "sdkconfig.h"
}

#if !CONFIG_FREERTOS_USE_TIMERS
#error "TwaiDriver needs CONFIG_FREERTOS_USE_TIMERS=y: bus-off recovery runs on the FreeRTOS timer task"
#endif

namespace {
constexpr const char* TAG = "TwaiDriver";
}

TwaiDriver::TwaiDriver(twai_node_handle_t nodeHandle, size_t rxQueueDepth, uint32_t txTimeoutMs)
    : nodeHandle_(nodeHandle),
      rxQueue_(xQueueCreate(
          static_cast<UBaseType_t>(rxQueueDepth > 0 ? rxQueueDepth : 1),
          sizeof(CanFrame))),
      txLock_(xSemaphoreCreateMutex()),
      txDoneSem_(xSemaphoreCreateBinary()),
      txTimeoutMs_(txTimeoutMs) {}

TwaiDriver::~TwaiDriver() {
    // A recovery queued on the timer task still points at this object.
    while (pendingRecoveries_.load(std::memory_order_acquire) != 0U) {
        vTaskDelay(1);
    }

    if (rxQueue_ != nullptr) {
        vQueueDelete(rxQueue_);
        rxQueue_ = nullptr;
    }

    if (txDoneSem_ != nullptr) {
        vSemaphoreDelete(txDoneSem_);
        txDoneSem_ = nullptr;
    }

    if (txLock_ != nullptr) {
        vSemaphoreDelete(txLock_);
        txLock_ = nullptr;
    }
}

bool TwaiDriver::init() {
    if (nodeHandle_ == nullptr) {
        return false;
    }

    if (rxQueue_ == nullptr) {
        return false;
    }

    if (txDoneSem_ == nullptr || txLock_ == nullptr) {
        return false;
    }

#if CONFIG_TWAI_ISR_CACHE_SAFE
    // The callbacks dereference `this`, and ESP-IDF's ISR reads txFrame_,
    // while the flash cache may be off, so the driver object can't live in
    // PSRAM. (FreeRTOS queues and semaphores are always in internal RAM.)
    if (!esp_ptr_internal(this)) {
        ESP_LOGE(TAG, "init failed: TwaiDriver must be in internal RAM when CONFIG_TWAI_ISR_CACHE_SAFE=y");
        return false;
    }
#else
    // Runtime warning, not #warning: ESP-IDF builds components with -Werror.
    ESP_LOGW(TAG, "CONFIG_TWAI_ISR_CACHE_SAFE is off: RX frames can be lost "
                  "without being counted during flash writes (NVS, OTA, flash logging)");
#endif

    twai_event_callbacks_t callbacks = {};
    callbacks.on_rx_done     = &TwaiDriver::onRxDone;
    callbacks.on_tx_done     = &TwaiDriver::onTxDone;
    callbacks.on_state_change = &TwaiDriver::onStateChange;

    esp_err_t err = twai_node_register_event_callbacks(
        nodeHandle_,
        &callbacks,
        this
    );

    return err == ESP_OK;
}

// No logging on failure: a sender at 100 Hz on a dead bus would block on the
// console. Failures are counted in txFailCount_ instead.
bool TwaiDriver::transmit(const CanFrame& frame) {
    if (nodeHandle_ == nullptr || txLock_ == nullptr || txDoneSem_ == nullptr ||
        frame.dlc > sizeof(txBuffer_)) {
        txFailCount_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    // One budget covers waiting for the lock and waiting for TX done.
    const TickType_t start  = xTaskGetTickCount();
    const TickType_t budget = pdMS_TO_TICKS(txTimeoutMs_);

    if (xSemaphoreTake(txLock_, budget) != pdTRUE) {
        txFailCount_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    bool sent = false;

    // Bus-off or disabled (ESP-IDF reports both as TWAI_ERROR_BUS_OFF):
    // twai_node_transmit() would reject the frame and log, so fail fast.
    // Asking ESP-IDF rather than keeping our own flag: enable() changes the
    // state without a state-change callback.
    twai_node_status_t status = {};
    const bool busOff = (twai_node_get_info(nodeHandle_, &status, nullptr) != ESP_OK) ||
                        (status.state == TWAI_ERROR_BUS_OFF);

    // Frame still in flight: ESP-IDF still owns txFrame_/txBuffer_.
    if (!busOff && !txInFlight_.load(std::memory_order_acquire)) {
        std::memset(txBuffer_, 0, sizeof(txBuffer_));
        std::memcpy(txBuffer_, frame.data, frame.dlc);

        txFrame_ = {};
        txFrame_.header.id  = frame.id;
        txFrame_.header.ide = frame.extended;
        txFrame_.header.rtr = false;
        txFrame_.header.fdf = false;
        txFrame_.buffer     = txBuffer_;
        txFrame_.buffer_len = frame.dlc;

        const uint32_t seq = txSeq_.load(std::memory_order_relaxed) + 1U;
        txSeq_.store(seq, std::memory_order_relaxed);
        // Set before handing the frame over: the TX-done interrupt can fire
        // before twai_node_transmit() returns.
        txInFlight_.store(true, std::memory_order_release);

        if (twai_node_transmit(nodeHandle_, &txFrame_, 0) != ESP_OK) {
            // ESP-IDF didn't keep the pointer (it checks before queueing).
            txInFlight_.store(false, std::memory_order_release);
        } else {
            for (;;) {
                const TickType_t elapsed   = xTaskGetTickCount() - start;
                const TickType_t remaining = (elapsed < budget) ? (budget - elapsed) : 0;
                if (xSemaphoreTake(txDoneSem_, remaining) != pdTRUE) {
                    // Timed out. The frame stays in flight until ESP-IDF
                    // finishes with it; finishTxFromIsr() clears the flag.
                    break;
                }
                if (txDoneSeq_.load(std::memory_order_acquire) == seq) {
                    sent = txSuccess_.load(std::memory_order_relaxed);
                    break;
                }
                // Late signal from an earlier frame that timed out: keep waiting.
            }
        }
    }

    xSemaphoreGive(txLock_);

    if (!sent) {
        txFailCount_.fetch_add(1, std::memory_order_relaxed);
    }
    return sent;
}

bool TwaiDriver::receive(CanFrame& frame, uint32_t timeoutMs) {
    if (rxQueue_ == nullptr) {
        return false;
    }

    TickType_t ticks = 0;
    if (timeoutMs == 0U) {
        ticks = 0;
    } else if (timeoutMs == static_cast<uint32_t>(portMAX_DELAY)) {
        ticks = portMAX_DELAY;
    } else {
        ticks = pdMS_TO_TICKS(timeoutMs);
    }

    return xQueueReceive(rxQueue_, &frame, ticks) == pdTRUE;
}

uint32_t TwaiDriver::getDroppedCount() const {
    return rxDroppedCount_.load(std::memory_order_relaxed);
}

uint32_t TwaiDriver::getErrorCount() const {
    return rxErrorCount_.load(std::memory_order_relaxed);
}

uint32_t TwaiDriver::getBusOffCount() const {
    return busOffCount_.load(std::memory_order_relaxed);
}

uint32_t TwaiDriver::getRecoveryFailCount() const {
    return recoveryFailCount_.load(std::memory_order_relaxed);
}

uint32_t TwaiDriver::getTxFailCount() const {
    return txFailCount_.load(std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// TWAI callbacks: these run inside the TWAI interrupt.
//
// - No logging, no blocking calls, FromISR FreeRTOS APIs only.
// - IRAM_ATTR, and everything they call must also be in IRAM or ROM,
//   so they keep working with CONFIG_TWAI_ISR_CACHE_SAFE while flash is busy.
// - Return whether a higher-priority task was woken. ESP-IDF ORs the
//   results and yields once at the end of the ISR.
// ---------------------------------------------------------------------------

bool IRAM_ATTR TwaiDriver::onRxDone(twai_node_handle_t handle,
                                    const twai_rx_done_event_data_t*,
                                    void* userCtx) {
    if (handle == nullptr || userCtx == nullptr) {
        return false;
    }

    auto* self = static_cast<TwaiDriver*>(userCtx);
    if (self->rxQueue_ == nullptr) {
        return false;
    }

    uint8_t rxBuffer[8] = {0};

    twai_frame_t rxFrame = {};
    rxFrame.buffer = rxBuffer;
    rxFrame.buffer_len = sizeof(rxBuffer);

    if (twai_node_receive_from_isr(handle, &rxFrame) != ESP_OK) {
        self->rxErrorCount_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    CanFrame frame = {};
    frame.id = rxFrame.header.id;
    frame.extended = rxFrame.header.ide;
    // Plain ternary instead of std::min: an out-of-line std::min would be in flash.
    frame.dlc = static_cast<uint8_t>(
        rxFrame.buffer_len < sizeof(frame.data) ? rxFrame.buffer_len : sizeof(frame.data)
    );

    std::memset(frame.data, 0, sizeof(frame.data));
    std::memcpy(frame.data, rxBuffer, frame.dlc);

    BaseType_t higherPriorityTaskWoken = pdFALSE;
    if (xQueueSendFromISR(self->rxQueue_, &frame, &higherPriorityTaskWoken) != pdTRUE) {
        self->rxDroppedCount_.fetch_add(1, std::memory_order_relaxed);
    }

    return higherPriorityTaskWoken == pdTRUE;
}

bool IRAM_ATTR TwaiDriver::onTxDone(twai_node_handle_t,
                                    const twai_tx_done_event_data_t* eventData,
                                    void* userCtx) {
    if (eventData == nullptr || userCtx == nullptr) {
        return false;
    }

    auto* self = static_cast<TwaiDriver*>(userCtx);
    if (self->txDoneSem_ == nullptr) {
        return false;
    }

    // Only our frame, and only once: it may already have been failed at bus-off.
    if (eventData->done_tx_frame != &self->txFrame_ ||
        !self->txInFlight_.load(std::memory_order_acquire)) {
        return false;
    }

    BaseType_t higherPriorityTaskWoken = pdFALSE;
    self->finishTxFromIsr(eventData->is_tx_success, &higherPriorityTaskWoken);

    return higherPriorityTaskWoken == pdTRUE;
}

bool IRAM_ATTR TwaiDriver::onStateChange(twai_node_handle_t handle,
                                         const twai_state_change_event_data_t* eventData,
                                         void* userCtx) {
    if (handle == nullptr || eventData == nullptr || userCtx == nullptr) {
        return false;
    }

    if (eventData->new_sta != TWAI_ERROR_BUS_OFF) {
        return false;
    }

    auto* self = static_cast<TwaiDriver*>(userCtx);
    self->busOffCount_.fetch_add(1, std::memory_order_relaxed);

    BaseType_t higherPriorityTaskWoken = pdFALSE;

    // The hardware drops the frame being sent at bus-off, and ESP-IDF never
    // reports it through on_tx_done. Fail it now so transmit() wakes up.
    if (self->txInFlight_.load(std::memory_order_acquire)) {
        self->finishTxFromIsr(false, &higherPriorityTaskWoken);
    }

    // twai_node_recover() logs and isn't in IRAM, so it can't run here.
    // Hand it to the FreeRTOS timer task instead.
    self->pendingRecoveries_.fetch_add(1, std::memory_order_relaxed);

    if (xTimerPendFunctionCallFromISR(&TwaiDriver::recoverFromBusOff, self, 0,
                                      &higherPriorityTaskWoken) != pdPASS) {
        // Timer command queue full: the node stays bus-off.
        self->pendingRecoveries_.fetch_sub(1, std::memory_order_relaxed);
        self->recoveryFailCount_.fetch_add(1, std::memory_order_relaxed);
    }

    return higherPriorityTaskWoken == pdTRUE;
}

void IRAM_ATTR TwaiDriver::finishTxFromIsr(bool success, BaseType_t* higherPriorityTaskWoken) {
    // Order matters: result, then which frame it belongs to, then release the
    // storage. transmit() matches txDoneSeq_ so a late signal from a frame
    // that already timed out can't be mistaken for the current one.
    txSuccess_.store(success, std::memory_order_relaxed);
    txDoneSeq_.store(txSeq_.load(std::memory_order_relaxed), std::memory_order_release);
    txInFlight_.store(false, std::memory_order_release);
    (void)xSemaphoreGiveFromISR(txDoneSem_, higherPriorityTaskWoken);
}

// ---------------------------------------------------------------------------
// Task context (FreeRTOS timer task): logging and non-ISR APIs are fine here.
// ---------------------------------------------------------------------------

void TwaiDriver::recoverFromBusOff(void* driver, uint32_t) {
    auto* self = static_cast<TwaiDriver*>(driver);

    ESP_LOGW(TAG, "Bus-off detected (count: %lu), starting recovery",
             static_cast<unsigned long>(self->busOffCount_.load(std::memory_order_relaxed)));

    // The controller returns to error-active after it sees 128 sequences of
    // 11 recessive bits; on_state_change then reports TWAI_ERROR_ACTIVE.
    const esp_err_t err = twai_node_recover(self->nodeHandle_);
    if (err != ESP_OK) {
        self->recoveryFailCount_.fetch_add(1, std::memory_order_relaxed);
        ESP_LOGE(TAG, "Bus-off recovery failed: %s", esp_err_to_name(err));
    }

    // Last access to `self`: the destructor waits for this to reach zero.
    self->pendingRecoveries_.fetch_sub(1, std::memory_order_release);
}
