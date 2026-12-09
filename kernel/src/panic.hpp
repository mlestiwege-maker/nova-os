#ifndef NOVA_PANIC_HPP
#define NOVA_PANIC_HPP

namespace nova::panic {

void halt(const char *reason);
void assert_failed(const char *expr, const char *file, int line);

}

#endif
