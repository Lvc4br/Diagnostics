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
    diag_handle duplicate = NULL;
    if (diag_initialize(&config, &duplicate) != DIAG_E_STORAGE_UNAVAILABLE || duplicate != NULL) {
        fprintf(stderr, "second writer was not rejected\\n");
        if (duplicate) diag_shutdown(&duplicate, 5000);
        diag_shutdown(&handle, 5000);
        return 20;
    }
    diag_event event = {0};
    event.struct_size = (uint32_t)sizeof(event);
    event.event_code = 0; event.severity = DIAG_SEVERITY_INFO; event.operation_code = 1;
    uint64_t id = 0;
    if (diag_emit_event(handle, &event, &id) != DIAG_E_INVALID_ARGUMENT) {
        fprintf(stderr, "invalid event was not rejected\\n");
        diag_shutdown(&handle, 5000);
        return 11;
    }
    event.event_code = 8;
    if (diag_emit_event(handle, &event, &id) != DIAG_E_INVALID_ARGUMENT) {
        fprintf(stderr, "unknown event code was not rejected\\n");
        diag_shutdown(&handle, 5000);
        return 19;
    }
    event.event_code = DIAG_EVENT_APP_START;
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
    /* Append an incomplete tail: initialization must reject it without truncation. */
    char journal_path[32768];
    if (snprintf(journal_path, sizeof(journal_path), "%s/events.bin", directory) <= 0)
        return 12;
    FILE* journal = fopen(journal_path, "ab");
    if (!journal) return 13;
    if (fputc(0x5a, journal) == EOF) { fclose(journal); return 14; }
    if (fclose(journal) != 0) return 14;
    journal = fopen(journal_path, "rb");
    if (!journal || fseek(journal, 0, SEEK_END) != 0) return 15;
    const long damaged_size = ftell(journal);
    fclose(journal);
    diag_handle rejected = NULL;
    rc = diag_initialize(&config, &rejected);
    if (rc != DIAG_E_STORAGE_UNAVAILABLE || rejected != NULL) {
        fprintf(stderr, "damaged journal was not rejected\\n");
        if (rejected) diag_shutdown(&rejected, 5000);
        return 16;
    }
    journal = fopen(journal_path, "rb");
    if (!journal || fseek(journal, 0, SEEK_END) != 0) return 17;
    const long preserved_size = ftell(journal);
    fclose(journal);
    if (damaged_size != preserved_size) {
        fprintf(stderr, "damaged journal was modified\\n");
        return 18;
    }
    return 0;
}
