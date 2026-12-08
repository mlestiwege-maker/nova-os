#ifndef NOVA_PCI_HPP
#define NOVA_PCI_HPP

#include <cstdint>

namespace nova::pci {

void initialize();
std::uint16_t config_read16(std::uint8_t bus, std::uint8_t device,
                            std::uint8_t function, std::uint8_t offset);

}

#endif
