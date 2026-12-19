# CANModule

A modular, DBC-driven CAN library for FSAE embedded systems. Designed to be hardware-agnostic at the core, strongly typed through code generation, and safe for use in multi-task RTOS environments.

Currently targets **ESP32-S3 with ESP-IDF v6.0** via the TWAI peripheral, with a platform abstraction layer that allows porting to other hardware.

---

## Architecture

The library is split into three layers:

```
core/          Platform-independent interfaces and logic
generated/     Auto-generated from your DBC file (messages, codec, registry, state cache)
platform/      Hardware-specific implementations
  freertos/    FreeRTOS mutex (works on any MCU running FreeRTOS)
  espidf/      ESP32 TWAI driver and stack factory
```

The user-facing entry point is `CanStack`, which wires everything together. You never touch the driver, mutex, or codec directly.

---

## Prerequisites

- ESP-IDF v6.0+
- `CONFIG_TWAI_ISR_CACHE_SAFE=y` in `sdkconfig` (see [Required sdkconfig](#required-sdkconfig))
- Python 3.10+ (for code generation)
- PyYAML (`pip install pyyaml`)
- A DBC file describing your vehicle CAN network
- An `ownership.yaml` config mapping DBC node names to module identifiers

---

## Project Setup

### 1. Add as a submodule

```bash
git submodule add https://github.com/Western-Formula-Racing/CANModule components/CANModule
git submodule update --init --recursive
```

### 2. Add to your CMakeLists.txt

```cmake
idf_component_register(
    SRCS
        core/src/CanInterface.cpp
        core/src/CanPermissions.cpp
        core/src/CanStack.cpp
        generated/src/CanCodec.cpp
        generated/src/CanStateCacheUpdate.cpp
        platform/freertos/src/FreeRtosMutex.cpp
        platform/espidf/src/TwaiDriver.cpp
        platform/espidf/src/TwaiStackFactory.cpp
    INCLUDE_DIRS
        core/include
        generated/include
        platform/freertos/include
        platform/espidf/include
    REQUIRES
        freertos
        esp_driver_twai
)
```

---

## Code Generation

The generated files (`CanMessages.hpp`, `CanCodec.hpp`, `CanStateCache.hpp`, etc.) are produced from your DBC file. **You must re-run the generator whenever the DBC changes.**

### File layout expected by the generator

```
your-project/
  dbc/
    WFR25.dbc          ← your DBC file
  config/
    ownership.yaml     ← module ownership config
  scripts/
    generate_can.py    ← the generator
```

### Running the generator

```bash
python scripts/generate_can.py
```

This writes all generated files into `generated/include/can_gen/` and `generated/src/`.

### ownership.yaml

This file maps DBC node names to `CanModule` enum values. It controls which module is allowed to transmit which messages.

```yaml
node_map:
  INV: MODULE_INV
  ORIONBMS: MODULE_ORIONBMS
  VCU: MODULE_ECU
  CUSTOMBMS: MODULE_BMS
  ELCON: MODULE_ELCON
  MOBO: MODULE_MOBO
  BASESTATION: MODULE_BASESTATION

# Override individual messages if the DBC sender is wrong
overrides:
  # PackStatus: MODULE_BMS
```

If you add a new node to the DBC, add it here and regenerate.

---

## Usage

### Single include

```cpp
#include "can/WFRCanModule.hpp"
```

This pulls in everything: core, generated, and platform headers.

---

### Setting up the CAN stack

`CanStack` is the top-level object. Create it once at startup using `CanStackConfig`.

```cpp
#include "can/WFRCanModule.hpp"

CanStack gCanStack;

void initCan() {
    CanStackConfig config;
    config.platform     = CanPlatform::EspTwai;
    config.module       = CanModule::MODULE_ECU;   // identity of THIS node
    config.txPin        = GPIO_NUM_5;
    config.rxPin        = GPIO_NUM_4;
    config.bitrate      = 500000;                  // 500 kbps
    config.rxQueueDepth = 32;

    gCanStack = CanStack::create(config);

    if (!gCanStack.isValid()) {
        ESP_LOGE("CAN", "Failed to create CAN stack");
        return;
    }

    if (!gCanStack.start()) {
        ESP_LOGE("CAN", "Failed to start CAN stack");
        return;
    }
}
```

**`CanStackConfig` fields:**

| Field | Default | Description |
|---|---|---|
| `platform` | `EspTwai` | Platform backend |
| `module` | `MODULE_UNKNOWN` | Identity of this node — must match ownership.yaml |
| `txPin` | `-1` | GPIO pin for CAN TX |
| `rxPin` | `-1` | GPIO pin for CAN RX |
| `bitrate` | `500000` | Bus bitrate in bits/second |
| `rxQueueDepth` | `32` | RX frame queue depth |
| `rxFilter` | empty | Whitelist of messages to receive; empty accepts everything (see [RX filtering](#rx-filtering)) |
| `espidf.txQueueDepth` | `5` | ESP-IDF TX queue depth. The driver keeps one frame in flight at a time, so values above 1 aren't used |
| `espidf.failRetryCount` | `-1` | `-1` retransmits until sent (standard CAN). Any other value sends single-shot on the ESP32-S3: no retry after a bus error or lost arbitration |
| `espidf.busOffIndicatorPin` | `-1` | Optional GPIO for bus-off indicator |
| `espidf.enableListenOnly` | `false` | Monitor-only mode, no TX |

---

### Receiving messages (RX task)

Create a dedicated FreeRTOS task that calls `receiveAnyAndUpdate()` in a loop. This is the only task that writes to the internal state cache.

```cpp
void rxTask(void* arg) {
    while (true) {
        // Blocks for up to 10ms waiting for a frame.
        // Decodes and writes to the internal cache under mutex protection.
        gCanStack.can().receiveAnyAndUpdate(10);
    }
}

// In your app_main or init:
xTaskCreate(rxTask, "can_rx", 4096, nullptr, 5, nullptr);
```

---

### RX filtering

*Added in this fork.* Give the stack a whitelist and every frame that is not on it is dropped. An empty filter (the default) accepts everything.

```cpp
CanStackConfig config;
// ...pins, bitrate, module...
config.rxFilter.add(CanMessageId::CAN_MSG_M165_MOTOR_POSITION_INFO);
config.rxFilter.add(CanMessageId::CAN_MSG_M167_VOLTAGE_INFO);
gCanStack = CanStack::create(config);
```

The filter works in two layers:

1. **Hardware (at init):** `createEspTwaiStack()` programs the TWAI controller's mask filter before the node is enabled. A mask filter can only say "these bits must match", so it lets through a superset of your list. If the list mixes 11-bit and 29-bit IDs, one mask filter cannot express that, so the hardware stays open and a warning is logged.
2. **Software (every received frame):** `CanInterface` checks each frame against the exact list. A dropped frame is not decoded, does not touch the state cache, does not fire the RX callback, and `receiveAnyAndUpdate()` / `receiveRaw()` return `false` for it. Frames that are not in the DBC registry are dropped too.

The software filter can also be changed at runtime (takes the CAN mutex):

```cpp
CanMessageId wanted[] = { CanMessageId::CAN_MSG_VCU_PDM_REAR_CMD };
gCanStack.can().setRxFilter(wanted, 1);
gCanStack.can().clearRxFilter();           // accept everything again
```

The hardware filter can only be set at creation. Up to `CanRxFilter::kMaxEntries` (64) messages fit in `config.rxFilter`.

---

### RX callback

*Added in this fork.* Register one function to run whenever a frame is accepted and decoded.

```cpp
static void onCanFrame(const CanFrame& frame, void* ctx) {
    if (frame.id == 2012 && !frame.extended) {   // or look the ID up in the registry
        // react to the message
    }
}

gCanStack.can().setRxCallback(onCanFrame, /*ctx=*/nullptr);
gCanStack.can().setRxCallback(nullptr);          // remove it
```

- It runs in the task that calls `receiveAnyAndUpdate()` (the RX task), **not** in an ISR, after the cache is updated and with no CAN lock held. It can use mutexes, call `snapshot()` or `send()`.
- Keep it short: the next frame is not read until it returns.
- Only frames that passed the RX filter and were decoded trigger it.
- Only one callback is stored; setting another replaces it.

---

### Reading received data (any task)

Any task that wants to read CAN state calls `snapshot()`. This takes the mutex, copies the entire cache, and releases immediately. You then work on the local copy — no lock held.

```cpp
void appTask(void* arg) {
    while (true) {
        // Get a consistent point-in-time copy of all received messages
        CanStateCache state = gCanStack.can().snapshot();

        // Check validity before using a value
        if (state.m167VoltageInfoValid) {
            float voltage = state.m167VoltageInfo.iNVDCBusVoltage;
            ESP_LOGI("APP", "DC Bus Voltage: %.1f V", voltage);
        }

        if (state.m165MotorPositionInfoValid) {
            int16_t rpm = state.m165MotorPositionInfo.iNVMotorSpeed;
            ESP_LOGI("APP", "Motor Speed: %d RPM", rpm);
        }

        if (state.packStatusValid) {
            float packVoltage = state.packStatus.packSumVoltage;
            float soc         = state.packStatus.packSOC;
            ESP_LOGI("APP", "Pack: %.2f V, SOC: %.1f%%", packVoltage, soc);
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
```

**Every message in `CanStateCache` has two fields:**
- The message struct (e.g. `m167VoltageInfo`) containing all decoded signal values
- A `bool` validity flag (e.g. `m167VoltageInfoValid`) that is `true` once at least one frame has been received

Always check the validity flag before using a value, especially at startup.

---

### Sending messages (TX)

Use the typed `send<T>()` method. The library enforces that only the module declared as owner in `ownership.yaml` can transmit a given message. Attempting to send a message you don't own returns `CanError::NotAllowed`.

```cpp
// Build the message struct
M192CommandMessage cmd{};
cmd.vCUINVInverterEnable  = true;
cmd.vCUINVDirectionCommand = false;
cmd.vCUINVTorqueCommand   = 50.0f;   // Nm

// Send it — encoding and frame construction happen internally
CanError err = gCanStack.can().send(cmd);

if (err != CanError::Ok) {
    ESP_LOGE("CAN", "Send failed: %d", static_cast<int>(err));
}
```

**`CanError` values:**

| Value | Meaning |
|---|---|
| `Ok` | Frame transmitted successfully |
| `NotAllowed` | This module does not own this message |
| `UnknownMessage` | Message ID not found in the registry |
| `InvalidFrame` | DLC or ID mismatch against the registry |
| `DriverError` | Frame wasn't sent: not ACKed, bus error, bus-off, TX timeout, or the previous frame is still in flight |

---

### Typical RTOS task structure

```
┌─────────────────┐     receiveAnyAndUpdate()     ┌──────────────────┐
│    RX Task      │ ──────────────────────────►   │  CanStateCache   │
│  (priority 5)   │   writes under mutex           │  (internal)      │
└─────────────────┘                                └──────────────────┘
                                                           │
                                              snapshot()   │
                                                           ▼
┌─────────────────┐                           ┌──────────────────────┐
│  App/Control    │ ◄─────────────────────── │  Local copy of cache │
│  Task           │   lock-free read          │  (stack variable)    │
└─────────────────┘                           └──────────────────────┘

┌─────────────────┐     send<T>()
│    TX Task      │ ──────────────────────────► CAN bus
│                 │
└─────────────────┘
```

- **One RX task** calls `receiveAnyAndUpdate()` exclusively
- **All other tasks** read via `snapshot()` — never touch the cache directly
- **TX tasks** call `send<T>()` from any task context. Sends are serialized by the driver's own lock (not the state-cache mutex), so concurrent senders wait for each other: normally about 0.25 ms per 8-byte frame at 500 kbit/s, and at most the TX timeout (50 ms default) during a bus fault. `send()` returns `Ok` only once the frame is ACKed.

---

## Generated types

### Message structs

Each DBC message becomes a struct in `CanMessages.hpp`. Signal types are determined by their DBC definition:

| Condition | C++ type |
|---|---|
| 1-bit unsigned | `bool` |
| Scale ≠ 1.0 or offset ≠ 0.0 | `float` (physical value, already scaled) |
| Unsigned, no scale/offset | `uint8_t` / `uint16_t` / `uint32_t` |
| Signed, no scale/offset | `int8_t` / `int16_t` / `int32_t` |

Example:

```cpp
struct M172TorqueAndTimerInfoMessage {
    float iNVPowerOnTimer    = {};   // scaled signal → float
    float iNVTorqueFeedback  = {};
    float iNVCommandedTorque = {};
};

struct M165MotorPositionInfoMessage {
    int16_t iNVMotorSpeed       = {};  // signed, no scale → int16_t
    float   iNVElectricalAngle  = {};
    int16_t iNVFastMotorSpeed   = {};
};
```

You never encode or decode manually. The library handles all bit packing, scaling, and offset application internally.

---

## Bus health diagnostics

The driver tracks bus health counters accessible via the `TwaiDriver`:

```cpp
TwaiDriver* driver = getTwaiDriver(gCanStack);   // nullptr if the stack is invalid
if (driver) {
    uint32_t dropped  = driver->getDroppedCount();  // RX frames lost (queue overflow)
    uint32_t errors   = driver->getErrorCount();    // RX extraction errors
    uint32_t busOffs  = driver->getBusOffCount();   // Bus-off events (auto-recovery attempted)
    uint32_t recFails = driver->getRecoveryFailCount();  // Recoveries that couldn't be started
    uint32_t txFails  = driver->getTxFailCount();        // transmit() calls that returned false
}
```

### Accessing the ESP32 TWAI driver and node

*Added in this fork.* The stack exposes its internals so you can use ESP-IDF calls it does not wrap:

| Call | Returns |
|---|---|
| `gCanStack.driver()` | `ICanDriver&` (platform-independent) |
| `getTwaiDriver(gCanStack)` | `TwaiDriver*`: counters, `transmit()`, `receive()`; `nullptr` if invalid or not EspTwai |
| `gCanStack.nativeHandle()` | raw `void*` platform handle |
| `getTwaiNode(gCanStack)` | `twai_node_handle_t` for `esp_twai.h` calls; `nullptr` if invalid or not EspTwai |

```cpp
twai_node_status_t status;
twai_node_record_t record;
twai_node_get_info(getTwaiNode(gCanStack), &status, &record);   // node state, TEC/REC, bus errors
```

Do not call `twai_node_delete()` on the handle yourself: the stack owns it and frees it in its destructor.

Bus-off recovery is automatic. The `on_state_change` callback counts the bus-off and queues recovery on the FreeRTOS timer task, which calls `twai_node_recover()` and logs a warning. `twai_node_recover()` isn't safe to call from an interrupt, so it never runs in the callback. Recovery runs once no task above `CONFIG_FREERTOS_TIMER_TASK_PRIORITY` (default 1) is ready to run. Monitor `getBusOffCount()` and `getRecoveryFailCount()` from your fault logger; a non-zero recovery-fail count means the node may still be bus-off.

### Required sdkconfig

```
CONFIG_TWAI_ISR_CACHE_SAFE=y
CONFIG_FREERTOS_USE_TIMERS=y   # ESP-IDF default
```

- **`CONFIG_TWAI_ISR_CACHE_SAFE`**: lets the TWAI interrupt run while flash is busy (NVS writes, OTA, logging to a flash filesystem). Without it, frames that overflow the controller's RX FIFO during a flash write are discarded by ESP-IDF without being counted. The driver's callbacks are in IRAM to support this. `init()` logs a warning if it's off.
- **`CONFIG_FREERTOS_USE_TIMERS`**: bus-off recovery runs on the FreeRTOS timer task. The build fails if it's off.
- With cache-safe mode on, the `TwaiDriver` object must be in internal RAM, not PSRAM. `init()` returns `false` otherwise.

---

## Porting to a new platform

The core and generated layers have no platform dependency. To port:

1. Implement `ICanDriver` for your hardware's CAN peripheral
2. Implement `ICanMutex` if not using FreeRTOS (a `FreeRtosMutex` is already provided in `platform/freertos/`)
3. Write a factory function analogous to `createEspTwaiStack()` that wires your driver and mutex into a `CanStack`
4. Register your sources and includes in the build system

The `CanStack`, `CanInterface`, `CanStateCache`, and all generated code remain unchanged.

---

## File reference

| File | Layer | Description |
|---|---|---|
| `core/include/can/CanInterface.hpp` | Core | High-level send/receive/snapshot API |
| `core/include/can/CanStack.hpp` | Core | Top-level user-facing stack object |
| `core/include/can/CanStackConfig.hpp` | Core | Hardware-agnostic configuration struct, `CanRxFilter` |
| `core/include/can/CanError.hpp` | Core | Send error codes |
| `core/include/can/ICanDriver.hpp` | Core | Driver interface |
| `core/include/can/ICanMutex.hpp` | Core | Mutex interface |
| `generated/include/can_gen/CanMessages.hpp` | Generated | Typed message structs |
| `generated/include/can_gen/CanStateCache.hpp` | Generated | State cache struct |
| `generated/include/can_gen/CanModule.hpp` | Generated | Module ownership enum |
| `generated/include/can_gen/CanCodec.hpp` | Generated | Encode/decode functions |
| `platform/freertos/include/FreeRtosMutex.hpp` | Platform | FreeRTOS mutex implementation |
| `platform/espidf/include/can_platform/TwaiDriver.hpp` | Platform | ESP32 TWAI driver |
| `platform/espidf/include/can_platform/TwaiStackFactory.hpp` | Platform | ESP32 stack factory |
| `core/include/WFRCanModule.hpp` | Convenience | Single include for everything |

---

## Changes in this fork

| Change | Where |
|---|---|
| RX whitelist filter: hardware mask filter at init plus an exact software filter on every received frame (`CanRxFilter`, `CanStackConfig::rxFilter`, `CanInterface::setRxFilter()` / `clearRxFilter()`) | `CanStackConfig.hpp`, `CanInterface.hpp/.cpp`, `TwaiStackFactory.cpp` |
| Expose the TWAI driver and node (`CanStack::driver()`, `CanStack::nativeHandle()`, `getTwaiDriver()`, `getTwaiNode()`); `WFRCanModule.hpp` now includes `TwaiDriver.hpp` | `CanStack.hpp/.cpp`, `TwaiStackFactory.hpp/.cpp`, `WFRCanModule.hpp` |
| RX callback (`CanInterface::setRxCallback()`, `CanRxCallback`) fired after the cache update for each accepted, decoded frame | `CanInterface.hpp/.cpp` |
| `receiveRaw()` now also applies the RX filter | `CanInterface.cpp` |
| `scripts/generate_can.py` | Tooling | DBC → C++ code generator |
| `config/ownership.yaml` | Config | Message ownership mapping |