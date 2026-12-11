#include "diagnostics/diagnostics.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char** argv) {
    if (argc != 2) { fprintf(stderr, "usage: runtime_smoke <storage-directory>\n"); return 2; }
    const char app[] = "diagnostics-smoke";
    const char* directory = argv[1];
    diag_config config = {0};
    config.struct_size = (uint32_t)sizeof(config);
    config.abi_version = DIAG_ABI_VERSION_V1;
    config.application_id = app;
    config.application_id_size = (uint32_t)(sizeof(app) - 1);
    config.storage_directory = directory;
    config.storage_directory_size = (uint32_t)strlen(directory);
    diag_handle handle = NULL;
    diag_result rc = diag_initialize(&config, &handle);
    if (rc != DIAG_OK) { fprintf(stderr, "initialize failed: %d\n", (int)rc); return 3; }
    diag_event event = {0};
    event.struct_size = (uint32_t)sizeof(event);
    event.event_code = 1; event.severity = DIAG_SEVERITY_INFO; event.operation_code = 1;
    uint64_t id = 0;
    rc = diag_emit_event(handle, &event, &id);
    if (rc != DIAG_S_ACCEPTED) { fprintf(stderr, "emit failed: %d\n", (int)rc); diag_shutdown(&handle, 5000); return 4; }
    rc = diag_flush(handle, 5000);
    if (rc != DIAG_OK) { fprintf(stderr, "flush failed: %d\n", (int)rc); diag_shutdown(&handle, 5000); return 5; }
    diag_status status = {0}; status.struct_size = (uint32_t)sizeof(status);
    rc = diag_get_status(handle, &status);
    if (rc != DIAG_OK || status.persisted_events == 0) { fprintf(stderr, "status failed: %d\n", (int)rc); diag_shutdown(&handle, 5000); return 6; }
    printf("persisted=%llu event_id=%llu\n", (unsigned long long)status.persisted_events, (unsigned long long)id);
    rc = diag_shutdown(&handle, 5000);
    if (rc != DIAG_OK || handle != NULL) { fprintf(stderr, "shutdown failed: %d\n", (int)rc); return 7; }
    /* Reopen the journal and verify the durable event survived restart. */
    rc = diag_initialize(&config, &handle);
    if (rc != DIAG_OK) { fprintf(stderr, "reinitialize failed: %d\n", (int)rc); return 8; }
    status.struct_size = (uint32_t)sizeof(status);
    rc = diag_get_status(handle, &status);
    if (rc != DIAG_OK || status.persisted_events < 1 || status.pending_events != 0) {
        fprintf(stderr, "recovery check failed: %d\n", (int)rc);
        diag_shutdown(&handle, 5000);
        return 9;
    }
    rc = diag_shutdown(&handle, 5000);
    if (rc != DIAG_OK || handle != NULL) { fprintf(stderr, "second shutdown failed: %d\n", (int)rc); return 10; }
    return 0;
}
