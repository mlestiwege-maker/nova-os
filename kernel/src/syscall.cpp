#include "syscall.hpp"
#include "logger.hpp"

namespace nova::syscall {

void initialize() {
    log(LogLevel::INFO, "Syscall interface initialized (stub)");
}

}
