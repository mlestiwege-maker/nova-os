#include "heap.hpp"
#include "pmm.hpp"

#include <cstdint>

namespace {

constexpr std::size_t alignment = 16;

struct Block;

struct alignas(alignment) Arena {
    Arena *next;
    std::uint64_t physical_address;
    Block *first;
};

struct alignas(alignment) Block {
    std::size_t size;
    Block *next;
    Block *previous;
    bool is_free;
};

static_assert(sizeof(Arena) % alignment == 0);
static_assert(sizeof(Block) % alignment == 0);

Arena *arenas = nullptr;
bool heap_ready = false;

std::size_t align_up(std::size_t value) {
    return (value + alignment - 1) & ~(alignment - 1);
}

Arena *create_arena() {
    const std::uint64_t physical = nova::pmm::allocate_zeroed_page();
    if (physical == 0) {
        return nullptr;
    }

    auto *arena = static_cast<Arena *>(nova::pmm::physical_to_virtual(physical));
    if (arena == nullptr) {
        nova::pmm::free_page(physical);
        return nullptr;
    }

    auto *block = reinterpret_cast<Block *>(
        reinterpret_cast<std::uintptr_t>(arena) + sizeof(Arena));
    const std::size_t overhead = sizeof(Arena) + sizeof(Block);
    block->size = nova::pmm::page_size - overhead;
    block->next = nullptr;
    block->previous = nullptr;
    block->is_free = true;

    arena->physical_address = physical;
    arena->first = block;
    arena->next = arenas;
    arenas = arena;
    return arena;
}

}

namespace nova::heap {

bool initialize() {
    if (heap_ready) {
        return false;
    }
    heap_ready = true;
    return true;
}

void *allocate(std::size_t size) {
    if (!heap_ready) {
        return nullptr;
    }
    if (size == 0) {
        size = 1;
    }
    if (size > static_cast<std::size_t>(nova::pmm::page_size) -
                   sizeof(Arena) - sizeof(Block)) {
        return nullptr;
    }
    size = align_up(size);

    for (;;) {
        for (Arena *arena = arenas; arena != nullptr; arena = arena->next) {
            for (Block *block = arena->first; block != nullptr; block = block->next) {
                if (!block->is_free || block->size < size) {
                    continue;
                }

                const std::size_t remainder = block->size - size;
                if (remainder >= sizeof(Block) + alignment) {
                    auto *split = reinterpret_cast<Block *>(
                        reinterpret_cast<std::uintptr_t>(block + 1) + size);
                    split->size = remainder - sizeof(Block);
                    split->next = block->next;
                    split->previous = block;
                    split->is_free = true;
                    if (split->next != nullptr) {
                        split->next->previous = split;
                    }
                    block->next = split;
                    block->size = size;
                }

                block->is_free = false;
                return block + 1;
            }
        }

        if (create_arena() == nullptr) {
            return nullptr;
        }
    }
}

bool deallocate(void *pointer) {
    if (!heap_ready || pointer == nullptr) {
        return false;
    }

    for (Arena **arena_link = &arenas; *arena_link != nullptr;
         arena_link = &(*arena_link)->next) {
        Arena *arena = *arena_link;
        for (Block *block = arena->first; block != nullptr; block = block->next) {
            if (block + 1 != pointer) {
                continue;
            }
            if (block->is_free) {
                return false;
            }

            block->is_free = true;
            if (block->next != nullptr && block->next->is_free) {
                Block *next = block->next;
                block->size += sizeof(Block) + next->size;
                block->next = next->next;
                if (block->next != nullptr) {
                    block->next->previous = block;
                }
            }
            if (block->previous != nullptr && block->previous->is_free) {
                Block *previous = block->previous;
                previous->size += sizeof(Block) + block->size;
                previous->next = block->next;
                if (previous->next != nullptr) {
                    previous->next->previous = previous;
                }
                block = previous;
            }

            // Return a completely empty arena to the physical page allocator.
            if (block == arena->first && block->is_free && block->next == nullptr) {
                *arena_link = arena->next;
                nova::pmm::free_page(arena->physical_address);
            }
            return true;
        }
    }
    return false;
}

}
