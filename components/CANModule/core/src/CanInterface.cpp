#include "can/CanInterface.hpp"
#include "can/CanPermissions.hpp"
#include "can_gen/CanRegistry.hpp"

CanInterface::CanInterface(ICanDriver& driver, ICanMutex& mutex, IClock& clock, CanModule module)
    : driver_(driver), mutex_(mutex), clock_(clock), thisModule_(module) {}

CanError CanInterface::sendRaw(CanMessageId msg, const CanFrame& frame) {
    const MessageDefinition* def = getMessageDefinition(msg);
    if (def == nullptr) {
        return CanError::UnknownMessage;
    }

    if (!isAllowedToSend(thisModule_, msg)) {
        return CanError::NotAllowed;
    }

    if (def->canId != frame.id || def->dlc != frame.dlc || def->extended != frame.extended) {
        return CanError::InvalidFrame;
    }

    if (!driver_.transmit(frame)) {
        return CanError::DriverError;
    }

    return CanError::Ok;
}

bool CanInterface::frameAcceptedLocked(const CanFrame& frame) const {
    if (!filterActive_) {
        return true;
    }
    for (std::size_t i = 0; i < kMessageRegistrySize; i++) {
        if (kMessageRegistry[i].canId == frame.id &&
            kMessageRegistry[i].extended == frame.extended) {
            return accept_[i];
        }
    }
    return false;   // not in the DBC at all
}

void CanInterface::setRxFilter(const CanMessageId* msgs, std::size_t count) {
    mutex_.lock();
    for (std::size_t i = 0; i < kMessageRegistrySize; i++) {
        accept_[i] = false;
    }
    filterActive_ = (msgs != nullptr && count > 0);
    if (filterActive_) {
        for (std::size_t n = 0; n < count; n++) {
            for (std::size_t i = 0; i < kMessageRegistrySize; i++) {
                if (kMessageRegistry[i].msg == msgs[n]) {
                    accept_[i] = true;
                    break;
                }
            }
        }
    }
    mutex_.unlock();
}

void CanInterface::clearRxFilter() {
    setRxFilter(nullptr, 0);
}

void CanInterface::setRxCallback(CanRxCallback cb, void* userCtx) {
    mutex_.lock();
    rxCallback_ = cb;
    rxCallbackCtx_ = userCtx;
    mutex_.unlock();
}

bool CanInterface::receiveRaw(CanFrame& frame, uint32_t timeoutMs) {
    if (!driver_.receive(frame, timeoutMs)) {
        return false;
    }

    mutex_.lock();
    const bool accepted = frameAcceptedLocked(frame);
    mutex_.unlock();

    return accepted;
}

bool CanInterface::receiveAnyAndUpdate(uint32_t timeoutMs) {
    CanFrame frame{};
    if (!driver_.receive(frame, timeoutMs)) {
        return false;
    }

    const uint32_t now = clock_.nowMs();   // ← replaces the direct esp_timer call

    mutex_.lock();
    if (!frameAcceptedLocked(frame)) {
        mutex_.unlock();
        return false;
    }
    const bool updated = updateStateCacheFromFrame(frame, cache_, now);
    const CanRxCallback cb = rxCallback_;
    void* const cbCtx = rxCallbackCtx_;
    mutex_.unlock();

    // Run the callback with no lock held, so it may call snapshot() or send().
    if (updated && cb != nullptr) {
        cb(frame, cbCtx);
    }

    return updated;
}

CanStateCache CanInterface::snapshot() const {
    mutex_.lock();
    CanStateCache copy = cache_;
    mutex_.unlock();
    return copy;
}