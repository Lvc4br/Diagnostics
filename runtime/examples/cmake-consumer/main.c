#include <diagnostics/diagnostics.h>
int main(void) {
    uint32_t version = 0;
    if (diag_get_abi_version(&version) != DIAG_OK) return 1;
    return version == DIAG_ABI_VERSION_V1 ? 0 : 2;
}
