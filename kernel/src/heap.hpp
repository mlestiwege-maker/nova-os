#ifndef NOVA_HEAP_HPP
#define NOVA_HEAP_HPP

#include <cstddef>

namespace nova::heap {

// Enable heap allocations after the physical allocator and HHDM are ready.
bool initialize();

// Allocate up to one page of payload, aligned to 16 bytes. Returns nullptr
// when the request is too large or physical memory is exhausted.
void *allocate(std::size_t size);

// Release a pointer returned by allocate(). Returns false for unknown pointers.
bool deallocate(void *pointer);

}

#endif
