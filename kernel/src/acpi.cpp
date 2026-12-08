#include "acpi.hpp"
#include "pmm.hpp"

#include <cstddef>
#include <cstdint>

namespace {

struct __attribute__((packed)) Rsdp {
    char signature[8];
    std::uint8_t checksum;
    char oem_id[6];
    std::uint8_t revision;
    std::uint32_t rsdt_address;
    std::uint32_t length;
    std::uint64_t xsdt_address;
    std::uint8_t extended_checksum;
    std::uint8_t reserved[3];
};

struct __attribute__((packed)) SdtHeader {
    char signature[4];
    std::uint32_t length;
    std::uint8_t revision;
    std::uint8_t checksum;
    char oem_id[6];
    char oem_table_id[8];
    std::uint32_t oem_revision;
    std::uint32_t creator_id;
    std::uint32_t creator_revision;
};

struct __attribute__((packed)) MadtHeader {
    SdtHeader header;
    std::uint32_t local_apic_address;
    std::uint32_t flags;
};

struct __attribute__((packed)) MadtEntryHeader {
    std::uint8_t type;
    std::uint8_t length;
};

struct __attribute__((packed)) IoApicEntry {
    MadtEntryHeader header;
    std::uint8_t id;
    std::uint8_t reserved;
    std::uint32_t address;
    std::uint32_t gsi_base;
};

struct __attribute__((packed)) InterruptOverrideEntry {
    MadtEntryHeader header;
    std::uint8_t bus;
    std::uint8_t source;
    std::uint32_t gsi;
    std::uint16_t flags;
};

struct __attribute__((packed)) LocalApicAddressOverrideEntry {
    MadtEntryHeader header;
    std::uint16_t reserved;
    std::uint64_t address;
};

bool checksum_valid(const void *data, std::size_t length) {
    const auto *bytes = static_cast<const std::uint8_t *>(data);
    std::uint8_t sum = 0;
    for (std::size_t i = 0; i < length; ++i) {
        sum = static_cast<std::uint8_t>(sum + bytes[i]);
    }
    return sum == 0;
}

bool signature_is(const char *actual, const char *expected, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        if (actual[i] != expected[i]) return false;
    }
    return true;
}

std::uint64_t read_little_endian(const std::uint8_t *bytes,
                                 std::size_t width) {
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < width; ++i) {
        value |= static_cast<std::uint64_t>(bytes[i]) << (i * 8);
    }
    return value;
}

const SdtHeader *table_at(std::uint64_t physical_address) {
    return static_cast<const SdtHeader *>(
        nova::pmm::physical_to_virtual(physical_address));
}

const SdtHeader *find_madt(const Rsdp *rsdp) {
    const bool use_xsdt = rsdp->revision >= 2 && rsdp->xsdt_address != 0;
    const std::uint64_t root_address = use_xsdt
        ? rsdp->xsdt_address
        : rsdp->rsdt_address;
    const SdtHeader *root = table_at(root_address);
    if (root == nullptr || root->length < sizeof(SdtHeader) ||
        root->length > 1024 * 1024 ||
        !checksum_valid(root, root->length)) {
        return nullptr;
    }

    const std::size_t entry_size = use_xsdt ? sizeof(std::uint64_t)
                                             : sizeof(std::uint32_t);
    const std::size_t entries_length = root->length - sizeof(SdtHeader);
    if (entries_length % entry_size != 0) {
        return nullptr;
    }
    const auto *entries = reinterpret_cast<const std::uint8_t *>(root) +
                          sizeof(SdtHeader);
    const std::size_t count = entries_length / entry_size;
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint64_t address =
            read_little_endian(entries + i * entry_size, entry_size);
        const SdtHeader *candidate = table_at(address);
        if (candidate != nullptr && candidate->length >= sizeof(SdtHeader) &&
            candidate->length <= 1024 * 1024 &&
            signature_is(candidate->signature, "APIC", 4) &&
            checksum_valid(candidate, candidate->length)) {
            return candidate;
        }
    }
    return nullptr;
}

}

namespace nova::acpi {

bool discover_interrupt_routing(const void *rsdp_pointer,
                                InterruptRouting *routing) {
    if (rsdp_pointer == nullptr || routing == nullptr) {
        return false;
    }
    const auto *rsdp = static_cast<const Rsdp *>(rsdp_pointer);
    if (!signature_is(rsdp->signature, "RSD PTR ", 8) ||
        !checksum_valid(rsdp, 20)) {
        return false;
    }
    if (rsdp->revision >= 2 &&
        (rsdp->length < sizeof(Rsdp) || rsdp->length > 4096 ||
         !checksum_valid(rsdp, rsdp->length))) {
        return false;
    }

    const SdtHeader *table = find_madt(rsdp);
    if (table == nullptr || table->length < sizeof(MadtHeader)) {
        return false;
    }
    const auto *madt = reinterpret_cast<const MadtHeader *>(table);
    routing->local_apic_address = madt->local_apic_address;
    routing->io_apic_address = 0;
    routing->io_apic_gsi_base = 0;
    routing->pit_gsi = 0; // ISA IRQs map directly unless MADT overrides them.
    routing->pit_active_low = false;
    routing->pit_level_triggered = false;
    routing->keyboard_gsi = 1;
    routing->keyboard_active_low = false;
    routing->keyboard_level_triggered = false;
    routing->mouse_gsi = 12;
    routing->mouse_active_low = false;
    routing->mouse_level_triggered = false;

    std::size_t offset = sizeof(MadtHeader);
    while (offset + sizeof(MadtEntryHeader) <= table->length) {
        const auto *entry = reinterpret_cast<const MadtEntryHeader *>(
            reinterpret_cast<const std::uint8_t *>(table) + offset);
        if (entry->length < sizeof(MadtEntryHeader) ||
            entry->length > table->length - offset) {
            return false;
        }

        if (entry->type == 1 && entry->length >= sizeof(IoApicEntry) &&
            routing->io_apic_address == 0) {
            const auto *io = reinterpret_cast<const IoApicEntry *>(entry);
            routing->io_apic_address = io->address;
            routing->io_apic_gsi_base = io->gsi_base;
        } else if (entry->type == 2 &&
                   entry->length >= sizeof(InterruptOverrideEntry)) {
            const auto *override =
                reinterpret_cast<const InterruptOverrideEntry *>(entry);
            if (override->bus == 0 && override->source == 0) {
                const std::uint16_t polarity = override->flags & 0x3;
                const std::uint16_t trigger = (override->flags >> 2) & 0x3;
                if (polarity == 2 || trigger == 2) return false;
                routing->pit_gsi = override->gsi;
                routing->pit_active_low = polarity == 3;
                routing->pit_level_triggered = trigger == 3;
            } else if (override->bus == 0 && override->source == 1) {
                const std::uint16_t polarity = override->flags & 0x3;
                const std::uint16_t trigger = (override->flags >> 2) & 0x3;
                if (polarity == 2 || trigger == 2) return false;
                routing->keyboard_gsi = override->gsi;
                routing->keyboard_active_low = polarity == 3;
                routing->keyboard_level_triggered = trigger == 3;
            } else if (override->bus == 0 && override->source == 12) {
                const std::uint16_t polarity = override->flags & 0x3;
                const std::uint16_t trigger = (override->flags >> 2) & 0x3;
                if (polarity == 2 || trigger == 2) return false;
                routing->mouse_gsi = override->gsi;
                routing->mouse_active_low = polarity == 3;
                routing->mouse_level_triggered = trigger == 3;
            }
        } else if (entry->type == 5 &&
                   entry->length >= sizeof(LocalApicAddressOverrideEntry)) {
            const auto *override =
                reinterpret_cast<const LocalApicAddressOverrideEntry *>(entry);
            routing->local_apic_address = override->address;
        }
        offset += entry->length;
    }

    return routing->local_apic_address != 0 && routing->io_apic_address != 0;
}

}
