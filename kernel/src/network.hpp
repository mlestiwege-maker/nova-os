#ifndef NOVA_NETWORK_HPP
#define NOVA_NETWORK_HPP

#include <cstddef>

namespace nova::network {

void initialize();
void send_packet(const void *data, std::size_t size);
void detect_devices();

}

#endif
