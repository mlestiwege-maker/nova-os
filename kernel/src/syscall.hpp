#ifndef NOVA_SYSCALL_HPP
#define NOVA_SYSCALL_HPP

#include <cstdint>

namespace nova::syscall {

enum class Number : std::uint64_t {
    Exit = 0,
    Write = 1,
    Read = 2,
};

void initialize();
std::uint64_t dispatch(Number number, std::uint64_t arg0, std::uint64_t arg1);
void handle_syscall();

}

#endif
