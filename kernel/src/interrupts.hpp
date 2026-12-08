#ifndef INTERRUPTS_HPP
#define INTERRUPTS_HPP

#include <cstdint>

namespace nova {

void initialize_interrupts();
void initialize_timer(const void *rsdp);
std::uint64_t timer_ticks();

}

#endif
