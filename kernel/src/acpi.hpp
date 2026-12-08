#ifndef NOVA_ACPI_HPP
#define NOVA_ACPI_HPP

#include <cstdint>

namespace nova::acpi {

struct InterruptRouting {
    std::uint64_t local_apic_address;
    std::uint64_t io_apic_address;
    std::uint32_t io_apic_gsi_base;
    std::uint32_t pit_gsi;
    bool pit_active_low;
    bool pit_level_triggered;
    std::uint32_t keyboard_gsi;
    bool keyboard_active_low;
    bool keyboard_level_triggered;
    std::uint32_t mouse_gsi;
    bool mouse_active_low;
    bool mouse_level_triggered;
};

bool discover_interrupt_routing(const void *rsdp, InterruptRouting *routing);

}

#endif
