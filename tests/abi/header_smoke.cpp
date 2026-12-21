#include "../../include/diagnostics/diagnostics.h"

#include <cstddef>
#include <type_traits>

static_assert(sizeof(uint32_t) == 4, "uint32_t must be 32-bit");
static_assert(sizeof(uint64_t) == 8, "uint64_t must be 64-bit");
static_assert(std::is_standard_layout<diag_config>::value,
              "diag_config must remain standard-layout");
static_assert(std::is_standard_layout<diag_event>::value,
              "diag_event must remain standard-layout");
static_assert(std::is_standard_layout<diag_status>::value,
              "diag_status must remain standard-layout");
static_assert(offsetof(diag_event, struct_size) == 0, "ABI field order");

int main() {
    diag_event event{};
    event.struct_size = static_cast<uint32_t>(sizeof(event));
    event.severity = DIAG_SEVERITY_FATAL;
    return event.severity == DIAG_SEVERITY_FATAL ? 0 : 1;
}
