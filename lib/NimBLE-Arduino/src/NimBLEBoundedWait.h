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
extern volatile int g_nimbleDiscReason;         // the last client disconnect's reason (BLE_HS_ERR_HCI_BASE + HCI code)
extern volatile uint32_t g_nimbleWaitLost;       // waits that ended because the link was gone and no wake-up came
// Before a procedure starts: clear this task's notification. It used to be cleared after the start, so a reply (or a
// failure) that came back before the clear lost its wake-up: the wait timed out, ended the link, then waited forever
// for a callback that had already run (bench: DS1, "still stuck at step t after disconnect: restarting").
static inline void nimbleWaitPrep() {
#ifdef ulTaskNotifyValueClear
    ulTaskNotifyValueClear(xTaskGetCurrentTaskHandle(), ULONG_MAX);
#endif
}
// After the timeout: end the link, then wait for the failing procedure's callback. The host runs every pending
// procedure's callback (ble_gattc_connection_broken) before it deletes the connection (ble_gap_conn_broken), so once
// the connection is gone no GATT callback can still write to the caller's stack: return then even without a wake-up.
// (The disconnect event, which wakes connect() and secureConnection() through m_pTaskData, comes right after the
// delete in the host task: 100 ms more are allowed for it, and secureConnection() clears m_pTaskData itself.)
static inline void nimbleBoundedWait(uint16_t connId, uint32_t ms) {
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ms)) != pdFALSE) return;
    g_nimbleWaitTimeouts++;
    ble_gap_terminate(connId, BLE_ERR_REM_USER_CONN_TERM);
    for (;;) {
        if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(250)) != pdFALSE) return;
        struct ble_gap_conn_desc d;
        if (ble_gap_conn_find(connId, &d) != 0) { g_nimbleWaitLost++; ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100)); return; }
    }
}
