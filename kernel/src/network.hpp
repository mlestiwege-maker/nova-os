#ifndef NOVA_NETWORK_HPP
#include <cstddef>
#define NOVA_NETWORK_HPP

namespace nova::network {

void initialize();
void send_packet(const void *data, std::size_t size);

}

#endif
