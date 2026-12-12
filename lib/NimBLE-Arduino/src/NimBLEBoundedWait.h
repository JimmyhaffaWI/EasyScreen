// Local change (EasyScreen): bounded waits for GATT client procedures.
// NimBLE-Arduino 1.4.3 waits forever for a reply. A detector that never answers one request froze the link for
// minutes. Now, after `ms` with no reply, the link is ended; the host then fails the pending procedure, whose
// callback wakes this task (so the task data on the stack is never written after we return).
// The read/write/discovery callbacks used to ignore an event whose conn handle no longer matched the client's. When the
// disconnect was handled first (client conn id already cleared), the failing procedure's callback was dropped and this
// task waited forever (seen: step S stuck after "link ended", then the app watchdog restarted). Error events are now
// always delivered to the waiting task.
#pragma once
#include "nimconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#if defined(CONFIG_NIMBLE_CPP_IDF)
#include "host/ble_gap.h"
#else
#include "nimble/nimble/host/include/host/ble_gap.h"
#endif
#ifndef NIMBLE_GATT_WAIT_MS
#define NIMBLE_GATT_WAIT_MS 5000      // reads and writes
#endif
#ifndef NIMBLE_DISC_WAIT_MS
#define NIMBLE_DISC_WAIT_MS 15000     // service, characteristic and descriptor discovery
#endif
extern volatile uint32_t g_nimbleWaitTimeouts;   // how many times a peer didn't answer
static inline void nimbleBoundedWait(uint16_t connId, uint32_t ms) {
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ms)) != pdFALSE) return;
    g_nimbleWaitTimeouts++;
    ble_gap_terminate(connId, BLE_ERR_REM_USER_CONN_TERM);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}
