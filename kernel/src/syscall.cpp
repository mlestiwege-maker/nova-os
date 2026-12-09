#include "syscall.hpp"
#include "logger.hpp"

namespace nova::syscall {

void initialize() {
    log(LogLevel::INFO, "Syscall interface initialized");
}

std::uint64_t dispatch(Number number, std::uint64_t arg0, std::uint64_t arg1) {
    (void)arg0;
    (void)arg1;
    switch (number) {
        case Number::Exit:
            log(LogLevel::INFO, "Syscall: exit");
            return 0;
        case Number::Write:
            log(LogLevel::INFO, "Syscall: write");
            return 0;
        case Number::Read:
            log(LogLevel::INFO, "Syscall: read");
            return 0;
    }
    return static_cast<std::uint64_t>(-1);
}

void handle_syscall() {
    log(LogLevel::INFO, "Syscall handled (stub)");
}

}
