#include "interrupts.hpp"
#include "logger.hpp"
#include "pmm.hpp"
#include "vmm.hpp"
#include "acpi.hpp"
#include "scheduler.hpp"
#include "keyboard.hpp"
#include "mouse.hpp"

#include <cstdint>
#include <cstddef>

extern "C" void irq0_stub();
extern "C" void irq1_stub();
extern "C" void irq12_stub();

namespace {

struct __attribute__((packed)) IdtEntry {
    std::uint16_t offset_low;
    std::uint16_t selector;
    std::uint8_t ist;
    std::uint8_t attributes;
    std::uint16_t offset_middle;
    std::uint32_t offset_high;
    std::uint32_t reserved;
};

struct __attribute__((packed)) Idtr {
    std::uint16_t limit;
    std::uint64_t base;
};

static IdtEntry idt[256]{};

using Isr = void (*)();

#define DECLARE_ISR(n) extern "C" void isr_stub_##n();
DECLARE_ISR(0)
DECLARE_ISR(1)
DECLARE_ISR(2)
DECLARE_ISR(3)
DECLARE_ISR(4)
DECLARE_ISR(5)
DECLARE_ISR(6)
DECLARE_ISR(7)
DECLARE_ISR(8)
DECLARE_ISR(9)
DECLARE_ISR(10)
DECLARE_ISR(11)
DECLARE_ISR(12)
DECLARE_ISR(13)
DECLARE_ISR(14)
DECLARE_ISR(15)
DECLARE_ISR(16)
DECLARE_ISR(17)
DECLARE_ISR(18)
DECLARE_ISR(19)
DECLARE_ISR(20)
DECLARE_ISR(21)
DECLARE_ISR(22)
DECLARE_ISR(23)
DECLARE_ISR(24)
DECLARE_ISR(25)
DECLARE_ISR(26)
DECLARE_ISR(27)
DECLARE_ISR(28)
DECLARE_ISR(29)
DECLARE_ISR(30)
DECLARE_ISR(31)
#undef DECLARE_ISR

static Isr const exception_stubs[32] = {
    isr_stub_0,  isr_stub_1,  isr_stub_2,  isr_stub_3,
    isr_stub_4,  isr_stub_5,  isr_stub_6,  isr_stub_7,
    isr_stub_8,  isr_stub_9,  isr_stub_10, isr_stub_11,
    isr_stub_12, isr_stub_13, isr_stub_14, isr_stub_15,
    isr_stub_16, isr_stub_17, isr_stub_18, isr_stub_19,
    isr_stub_20, isr_stub_21, isr_stub_22, isr_stub_23,
    isr_stub_24, isr_stub_25, isr_stub_26, isr_stub_27,
    isr_stub_28, isr_stub_29, isr_stub_30, isr_stub_31
};

static void set_idt_gate(
    std::uint8_t vector,
    Isr handler,
    std::uint16_t code_selector
) {
    const std::uintptr_t address =
        reinterpret_cast<std::uintptr_t>(handler);

    idt[vector].offset_low =
        static_cast<std::uint16_t>(address & 0xFFFF);

    idt[vector].selector = code_selector;
    idt[vector].ist = 0;
    idt[vector].attributes = 0x8E;

    idt[vector].offset_middle =
        static_cast<std::uint16_t>((address >> 16) & 0xFFFF);

    idt[vector].offset_high =
        static_cast<std::uint32_t>((address >> 32) & 0xFFFFFFFF);

    idt[vector].reserved = 0;
}

static volatile std::uint64_t tick_count = 0;
static volatile std::uint32_t *local_apic = nullptr;

constexpr std::uint32_t lapic_id_register = 0x020;
constexpr std::uint32_t lapic_eoi_register = 0x0B0;
constexpr std::uint32_t lapic_spurious_register = 0x0F0;

static inline std::uint64_t read_msr(std::uint32_t msr) {
    std::uint32_t low, high;
    asm volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(msr));
    return (static_cast<std::uint64_t>(high) << 32) | low;
}

static inline void write_msr(std::uint32_t msr, std::uint64_t value) {
    asm volatile("wrmsr" : : "c"(msr), "a"(static_cast<std::uint32_t>(value)),
                 "d"(static_cast<std::uint32_t>(value >> 32)) : "memory");
}

static std::uint32_t io_apic_read(volatile std::uint32_t *io_apic,
                                  std::uint8_t register_index) {
    io_apic[0] = register_index;
    return io_apic[4]; // IOREGSEL at +0x00, IOWIN at +0x10.
}

static void io_apic_write(volatile std::uint32_t *io_apic,
                          std::uint8_t register_index,
                          std::uint32_t value) {
    io_apic[0] = register_index;
    io_apic[4] = value;
}

static inline void outb(std::uint16_t port, std::uint8_t value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static const char *exception_name(std::uint64_t vector) {
    switch (vector) {
        case 0:  return "Divide error";
        case 1:  return "Debug exception";
        case 2:  return "Non-maskable interrupt";
        case 3:  return "Breakpoint";
        case 4:  return "Overflow";
        case 5:  return "Bound range exceeded";
        case 6:  return "Invalid opcode";
        case 7:  return "Device not available";
        case 8:  return "Double fault";
        case 9:  return "Reserved exception";
        case 10: return "Invalid TSS";
        case 11: return "Segment not present";
        case 12: return "Stack-segment fault";
        case 13: return "General protection fault";
        case 14: return "Page fault";
        case 15: return "Reserved exception";
        case 16: return "x87 floating-point exception";
        case 17: return "Alignment check";
        case 18: return "Machine check";
        case 19: return "SIMD floating-point exception";
        case 20: return "Virtualization exception";
        case 21: return "Control protection exception";
        case 22: return "Reserved exception";
        case 23: return "Reserved exception";
        case 24: return "Reserved exception";
        case 25: return "Reserved exception";
        case 26: return "Reserved exception";
        case 27: return "Reserved exception";
        case 28: return "Hypervisor injection exception";
        case 29: return "VMM communication exception";
        case 30: return "Security exception";
        default: return "Reserved or unsupported exception";
    }
}

} // namespace

namespace nova {

void initialize_interrupts() {
    // Keep maskable interrupts disabled while setting up the IDT.
    asm volatile("cli" : : : "memory");

    std::uint16_t code_selector = 0;
    asm volatile("mov %%cs, %0" : "=r"(code_selector));

    for (std::uint8_t vector = 0; vector < 32; ++vector) {
        set_idt_gate(vector, exception_stubs[vector], code_selector);
    }

    const Idtr idtr = {
        static_cast<std::uint16_t>(sizeof(idt) - 1),
        reinterpret_cast<std::uint64_t>(&idt[0])
    };

    asm volatile("lidt %0" : : "m"(idtr) : "memory");

    log(LogLevel::INFO, "IDT initialized");
    log(LogLevel::INFO, "CPU exception handlers ready");
}

void initialize_timer(const void *rsdp) {
    // Keep interrupts disabled until the IDT, APIC route, and PIT are ready.
    asm volatile("cli" : : : "memory");

    std::uint16_t code_selector = 0;
    asm volatile("mov %%cs, %0" : "=r"(code_selector));
    set_idt_gate(32, irq0_stub, code_selector); // IRQ0 after PIC remapping.
    set_idt_gate(33, irq1_stub, code_selector); // IRQ1 after PIC remapping.
    set_idt_gate(34, irq12_stub, code_selector); // PS/2 mouse.

    acpi::InterruptRouting routing{};
    if (!acpi::discover_interrupt_routing(rsdp, &routing)) {
        log(LogLevel::ERROR, "ACPI MADT interrupt routing unavailable");
        return;
    }

    // Enable xAPIC mode at the local APIC address reported by ACPI.
    std::uint64_t apic_base_msr = read_msr(0x1B);
    apic_base_msr &= ~(std::uint64_t{1} << 10); // Disable x2APIC mode.
    apic_base_msr &= ~0x0000000FFFFFF000ULL;
    apic_base_msr |= routing.local_apic_address & 0x0000000FFFFFF000ULL;
    apic_base_msr |= (std::uint64_t{1} << 11);  // Enable xAPIC mode.
    write_msr(0x1B, apic_base_msr);

    const std::uint64_t lapic_physical = routing.local_apic_address;
    if (!nova::vmm::map_mmio_page(lapic_physical) ||
        !nova::vmm::map_mmio_page(routing.io_apic_address)) {
        log(LogLevel::ERROR, "APIC MMIO mapping failed");
        return;
    }
    local_apic = static_cast<volatile std::uint32_t *>(
        nova::pmm::physical_to_virtual(lapic_physical));
    auto *io_apic = static_cast<volatile std::uint32_t *>(
        nova::pmm::physical_to_virtual(routing.io_apic_address));
    if (local_apic == nullptr || io_apic == nullptr) {
        log(LogLevel::ERROR, "APIC mapping unavailable");
        return;
    }

    // Enable the local APIC and allow fixed-priority interrupts through.
    local_apic[0x0F0 / 4] = 0x100 | 0xFF;
    local_apic[0x080 / 4] = 0;

    const std::uint8_t max_redirection =
        static_cast<std::uint8_t>((io_apic_read(io_apic, 1) >> 16) & 0xFF);
    if (routing.pit_gsi < routing.io_apic_gsi_base ||
        routing.pit_gsi - routing.io_apic_gsi_base > max_redirection) {
        log(LogLevel::ERROR, "PIT GSI is outside the discovered IOAPIC");
        return;
    }
    const std::uint32_t apic_id = local_apic[lapic_id_register / 4] >> 24;
    const std::uint32_t redirection_index =
        routing.pit_gsi - routing.io_apic_gsi_base;
    const std::uint8_t low_register =
        static_cast<std::uint8_t>(0x10 + redirection_index * 2);
    io_apic_write(io_apic, low_register, 0x10000 | 32); // Mask while programming.
    io_apic_write(io_apic, low_register + 1, apic_id << 24);
    std::uint32_t route_flags = 32;
    if (routing.pit_active_low) route_flags |= 1U << 13;
    if (routing.pit_level_triggered) route_flags |= 1U << 15;
    io_apic_write(io_apic, low_register, route_flags);

    if (routing.keyboard_gsi < routing.io_apic_gsi_base ||
        routing.keyboard_gsi - routing.io_apic_gsi_base > max_redirection) {
        log(LogLevel::ERROR, "Keyboard GSI is outside the discovered IOAPIC");
        return;
    }
    const std::uint32_t keyboard_index =
        routing.keyboard_gsi - routing.io_apic_gsi_base;
    const std::uint8_t keyboard_low_register =
        static_cast<std::uint8_t>(0x10 + keyboard_index * 2);
    io_apic_write(io_apic, keyboard_low_register, 0x10000 | 33);
    io_apic_write(io_apic, keyboard_low_register + 1, apic_id << 24);
    std::uint32_t keyboard_flags = 33;
    if (routing.keyboard_active_low) keyboard_flags |= 1U << 13;
    if (routing.keyboard_level_triggered) keyboard_flags |= 1U << 15;
    io_apic_write(io_apic, keyboard_low_register, keyboard_flags);

    bool mouse_route_available = false;
    std::uint8_t mouse_low_register = 0;
    if (routing.mouse_gsi >= routing.io_apic_gsi_base &&
        routing.mouse_gsi - routing.io_apic_gsi_base <= max_redirection) {
        const std::uint32_t mouse_index =
            routing.mouse_gsi - routing.io_apic_gsi_base;
        mouse_low_register = static_cast<std::uint8_t>(0x10 + mouse_index * 2);
        io_apic_write(io_apic, mouse_low_register, 0x10000 | 34);
        io_apic_write(io_apic, mouse_low_register + 1, apic_id << 24);
        mouse_route_available = true;
    }

    // The IOAPIC now owns external IRQ delivery; mask the legacy PIC.
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);

    // Program PIT channel 0 for approximately 100 interrupts per second.
    constexpr std::uint32_t pit_frequency = 100;
    constexpr std::uint16_t divisor =
        static_cast<std::uint16_t>(1193182 / pit_frequency);
    outb(0x43, 0x36); // Channel 0, low/high byte, square-wave mode.
    outb(0x40, static_cast<std::uint8_t>(divisor & 0xFF));
    outb(0x40, static_cast<std::uint8_t>((divisor >> 8) & 0xFF));

    log(LogLevel::INFO, "PIT timer configured at 100 Hz");
    log(LogLevel::INFO, "ACPI IOAPIC timer route installed");
    log(LogLevel::INFO, "IOAPIC keyboard route installed");

    if (mouse_route_available && nova::mouse::initialize()) {
        std::uint32_t mouse_flags = 34;
        if (routing.mouse_active_low) mouse_flags |= 1U << 13;
        if (routing.mouse_level_triggered) mouse_flags |= 1U << 15;
        io_apic_write(io_apic, mouse_low_register, mouse_flags);
        log(LogLevel::INFO, "PS/2 mouse online");
    } else {
        log(LogLevel::WARNING, "PS/2 mouse unavailable; keyboard remains active");
    }

    // Enable maskable interrupts only after all setup is complete.
    asm volatile("sti" : : : "memory");
}

std::uint64_t timer_ticks() {
    return tick_count;
}

} // namespace nova

extern "C" std::uint64_t *nova_timer_irq_handler(std::uint64_t *saved_stack) {
    const std::uint64_t ticks = tick_count + 1;
    tick_count = ticks;

    // Acknowledge the local APIC before doing any logging.
    if (local_apic != nullptr) {
        local_apic[lapic_eoi_register / 4] = 0;
    }

    // Log only the first tick so periodic interrupts do not flood the screen.
    if (ticks == 1) {
        nova::log(nova::LogLevel::INFO, "PIT timer interrupt received");
    }
    if (saved_stack == nullptr) {
        return nullptr;
    }
    return nova::scheduler::schedule_from_interrupt(saved_stack);
}

extern "C" void nova_keyboard_irq_handler() {
    std::uint8_t value;
    asm volatile("inb $0x60, %0" : "=a"(value));
    nova::keyboard::enqueue_scancode(value);
    if (local_apic != nullptr) {
        local_apic[lapic_eoi_register / 4] = 0;
    }
}

extern "C" void nova_mouse_irq_handler() {
    nova::mouse::handle_irq();
    if (local_apic != nullptr) {
        local_apic[lapic_eoi_register / 4] = 0;
    }
}

extern "C" void nova_exception_handler(
    std::uint64_t vector,
    std::uint64_t error_code
) {
    nova::log(nova::LogLevel::ERROR, "FATAL CPU EXCEPTION");
    nova::log(nova::LogLevel::ERROR, exception_name(vector));

    // Numeric error-code formatting can be added when the kernel has a
    // suitable integer-to-text helper.
    (void)error_code;

    // Fatal exceptions are not recoverable in this initial kernel.
    for (;;) {
        asm volatile("cli; hlt");
    }
}
