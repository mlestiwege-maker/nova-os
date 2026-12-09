#include "panic.hpp"
#include "logger.hpp"

namespace nova::panic {

void halt(const char *reason) {
    log(LogLevel::ERROR, reason);
    for (;;) asm volatile("cli; hlt");
}

void assert_failed(const char *expr, const char *file, int line) {
    (void)expr; (void)file; (void)line;
    log(LogLevel::ERROR, "Assertion failed");
    halt("Assertion failed");
}

}
