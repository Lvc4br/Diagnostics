#ifndef DIAGNOSTICS_DIAGNOSTICS_H
#define DIAGNOSTICS_DIAGNOSTICS_H
/*
 * Diagnostics Runtime public C ABI.
 * Experimental v0.1 draft; not frozen until reviewed and tested.
 */
#include <stdint.h>

#if defined(_WIN32)
  #if defined(DIAG_BUILDING_RUNTIME)
    #define DIAG_API __declspec(dllexport)
  #else
    #define DIAG_API __declspec(dllimport)
  #endif
  #define DIAG_CALL __cdecl
#else
  #if defined(__GNUC__) || defined(__clang__)
    #define DIAG_API __attribute__((visibility("default")))
  #else
    #define DIAG_API
  #endif
  #define DIAG_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define DIAG_ABI_VERSION_V1 UINT32_C(0x00010000)
#define DIAG_CORRELATION_ID_SIZE 16u

typedef struct diag_runtime* diag_handle;
typedef int32_t diag_result;

#define DIAG_OK                         INT32_C(0)
#define DIAG_S_ACCEPTED                 INT32_C(1)
#define DIAG_S_ALREADY_STOPPING         INT32_C(2)
#define DIAG_E_INVALID_ARGUMENT         (-1)
#define DIAG_E_ABI_MISMATCH             (-2)
#define DIAG_E_NOT_INITIALIZED          (-3)
#define DIAG_E_QUEUE_FULL               (-4)
#define DIAG_E_STORAGE_UNAVAILABLE      (-5)
#define DIAG_E_TIMEOUT                  (-6)
#define DIAG_E_BUFFER_TOO_SMALL         (-7)
#define DIAG_E_UNSUPPORTED_VERSION      (-8)
#define DIAG_E_INTERNAL                 (-9)

#define DIAG_STATE_UNKNOWN              UINT32_C(0)
#define DIAG_STATE_NORMAL               UINT32_C(1)
#define DIAG_STATE_DEGRADED             UINT32_C(2)
#define DIAG_STATE_CRITICAL             UINT32_C(3)

#define DIAG_SEVERITY_INFO              UINT32_C(1)
#define DIAG_SEVERITY_WARNING           UINT32_C(2)
#define DIAG_SEVERITY_ERROR             UINT32_C(3)
#define DIAG_SEVERITY_FATAL             UINT32_C(4)

/* Initial allowlisted event catalog; codes are stable within ABI v1. */
#define DIAG_EVENT_APP_START             UINT32_C(1)
#define DIAG_EVENT_OPERATION_START       UINT32_C(2)
#define DIAG_EVENT_OPERATION_COMPLETE    UINT32_C(3)
#define DIAG_EVENT_WARNING               UINT32_C(4)
#define DIAG_EVENT_ERROR                 UINT32_C(5)
#define DIAG_EVENT_APP_SHUTDOWN           UINT32_C(6)
#define DIAG_EVENT_FATAL                 UINT32_C(7)

#define DIAG_EVENT_FLAG_NONE            UINT32_C(0)
#define DIAG_EVENT_FLAG_HAS_CORRELATION UINT32_C(1)

/* UTF-8 strings use byte lengths excluding NUL. Input memory is borrowed
 * only for the duration of the call; ownership remains with the caller. */
typedef struct diag_config {
    uint32_t struct_size;
    uint32_t abi_version;
    uint32_t flags;
    uint32_t reserved0;
    const char* application_id;
    uint32_t application_id_size;
    uint32_t reserved1;
    const char* storage_directory;
    uint32_t storage_directory_size;
} diag_config;

/* No free-form message, path, table value, document content, or user data. */
typedef struct diag_event {
    uint32_t struct_size;
    uint32_t event_code;
    uint32_t severity;
    uint32_t operation_code;
    int32_t result_code;
    uint32_t flags;
    uint64_t duration_ms;
    uint8_t correlation_id[DIAG_CORRELATION_ID_SIZE];
} diag_event;

typedef struct diag_status {
    uint32_t struct_size;
    uint32_t runtime_state;
    uint32_t supervisor_state;
    uint32_t flags;
    uint64_t accepted_events;
    uint64_t pending_events;
    uint64_t persisted_events;
    int32_t last_error;
    uint32_t reserved0;
} diag_status;

DIAG_API diag_result DIAG_CALL
diag_get_abi_version(uint32_t* version);

DIAG_API diag_result DIAG_CALL
diag_initialize(const diag_config* config, diag_handle* out_handle);

/* Optional Windows local Supervisor bridge. Configure before emitting events.
 * The Runtime always persists locally first; forwarding runs on its worker.
 * pipe_name_utf8 must be a local \\\\.\\pipe\\Diagnostics.* pipe name.
 * Non-Windows builds return DIAG_E_UNSUPPORTED_VERSION.
 */
DIAG_API diag_result DIAG_CALL
diag_supervisor_configure(diag_handle handle, const char* pipe_name_utf8,
                          uint32_t pipe_name_size);

/* Copies and validates the event before returning. ACCEPTED means queued,
 * not durably persisted. */
DIAG_API diag_result DIAG_CALL
diag_emit_event(diag_handle handle, const diag_event* event, uint64_t* out_event_id);

/* Bounded wait for local durable persistence; never call on a UI/main thread. */
DIAG_API diag_result DIAG_CALL
diag_flush(diag_handle handle, uint32_t timeout_ms);

/* Returns a non-blocking status snapshot. */
DIAG_API diag_result DIAG_CALL
diag_get_status(diag_handle handle, diag_status* out_status);

/*
 * Begins shutdown and attempts a bounded final flush.
 * On DIAG_OK, the handle is invalidated and set to NULL.
 * On DIAG_E_TIMEOUT, the handle remains valid in STOPPING state so the
 * caller can query status and retry shutdown; new events are rejected.
 * The caller must serialize shutdown against all other calls.
 */
DIAG_API diag_result DIAG_CALL
diag_shutdown(diag_handle* handle, uint32_t timeout_ms);

#ifdef __cplusplus
} /* extern "C" */
#endif
#endif /* DIAGNOSTICS_DIAGNOSTICS_H */
