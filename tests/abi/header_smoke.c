#include "../../include/diagnostics/diagnostics.h"

#include <stddef.h>

_Static_assert(sizeof(uint32_t) == 4, "uint32_t must be 32-bit");
_Static_assert(sizeof(uint64_t) == 8, "uint64_t must be 64-bit");
_Static_assert(offsetof(diag_config, struct_size) == 0, "ABI field order");
_Static_assert(offsetof(diag_event, struct_size) == 0, "ABI field order");
_Static_assert(offsetof(diag_status, struct_size) == 0, "ABI field order");

int main(void) {
    diag_config config = {0};
    diag_event event = {0};
    diag_status status = {0};

    config.struct_size = (uint32_t)sizeof(config);
    config.abi_version = DIAG_ABI_VERSION_V1;
    event.struct_size = (uint32_t)sizeof(event);
    event.severity = DIAG_SEVERITY_INFO;
    status.struct_size = (uint32_t)sizeof(status);

    return (config.abi_version == DIAG_ABI_VERSION_V1 &&
            event.severity == DIAG_SEVERITY_INFO &&
            status.struct_size == sizeof(status)) ? 0 : 1;
}
