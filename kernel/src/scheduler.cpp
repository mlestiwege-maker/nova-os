#include "scheduler.hpp"
#include "pmm.hpp"
#include "logger.hpp"

#include <cstddef>
#include <cstdint>

extern "C" [[noreturn]] void nova_task_trampoline();
extern "C" [[noreturn]] void nova_enter_interrupt_context(std::uint64_t *stack);

namespace {

constexpr std::size_t max_tasks = 8;
constexpr std::size_t no_task = static_cast<std::size_t>(-1);
constexpr std::size_t interrupt_frame_words = 20;

struct Task {
    std::uint64_t *interrupt_stack;
    std::uint64_t stack_physical;
    nova::scheduler::TaskEntry entry;
    nova::scheduler::TaskState state;
};

Task tasks[max_tasks]{};
std::size_t task_count = 0;
std::size_t current_task = no_task;
bool initialized = false;
bool started = false;

std::size_t next_runnable(std::size_t from) {
    for (std::size_t step = 1; step <= task_count; ++step) {
        const std::size_t candidate = (from + step) % task_count;
        if (tasks[candidate].state == nova::scheduler::TaskState::Runnable) return candidate;
    }
    return no_task;
}

}

namespace nova::scheduler {

bool initialize() {
    if (initialized || started) return false;
    task_count = 0;
    current_task = no_task;
    initialized = true;
    return true;
}

bool create_kernel_task(TaskEntry entry) {
    if (!initialized || started || entry == nullptr || task_count == max_tasks) {
        return false;
    }

    const std::uint64_t physical_stack = pmm::allocate_zeroed_page();
    if (physical_stack == 0) return false;
    auto *stack = static_cast<std::uint8_t *>(pmm::physical_to_virtual(physical_stack));
    if (stack == nullptr) {
        pmm::free_page(physical_stack);
        return false;
    }

    std::uint16_t code_selector;
    std::uint16_t stack_selector;
    asm volatile("mov %%cs, %0" : "=r"(code_selector));
    asm volatile("mov %%ss, %0" : "=r"(stack_selector));

    // Match timer.asm's 15 saved registers and the full 64-bit iretq frame.
    // In long mode iretq restores RSP and SS as well as RIP, CS, and RFLAGS.
    const auto stack_top = reinterpret_cast<std::uintptr_t>(stack) + pmm::page_size;
    const auto entry_stack = (stack_top & ~std::uintptr_t{15}) - 8;
    auto *frame = reinterpret_cast<std::uint64_t *>(
        entry_stack - interrupt_frame_words * sizeof(std::uint64_t));
    for (std::size_t i = 0; i < 15; ++i) frame[i] = 0;
    frame[15] = reinterpret_cast<std::uintptr_t>(&nova_task_trampoline);
    frame[16] = code_selector;
    frame[17] = 0x202;
    frame[18] = entry_stack;
    frame[19] = stack_selector;
    *reinterpret_cast<std::uint64_t *>(entry_stack) = 0;

    tasks[task_count++] = {frame, physical_stack, entry, nova::scheduler::TaskState::Runnable};
    return true;
}

std::size_t kernel_task_count() {
    return task_count;
}

[[noreturn]] void start() {
    if (!initialized || started || task_count == 0) {
        log(LogLevel::ERROR, "Scheduler cannot start");
        for (;;) asm volatile("cli; hlt");
    }

    log(LogLevel::INFO, "Preemptive scheduler started");
    started = true;
    current_task = 0;
    asm volatile("cli" : : : "memory");
    nova_enter_interrupt_context(tasks[current_task].interrupt_stack);
}

std::uint64_t *schedule_from_interrupt(std::uint64_t *interrupted_stack) {
    if (!started || current_task == no_task || task_count < 2) {
        return interrupted_stack;
    }

    tasks[current_task].interrupt_stack = interrupted_stack;
    const std::size_t next = next_runnable(current_task);
    if (next == no_task) return interrupted_stack;
    current_task = next;
    return tasks[current_task].interrupt_stack;
}

}

extern "C" [[noreturn]] void nova_task_trampoline() {
    if (current_task == no_task || tasks[current_task].entry == nullptr) {
        for (;;) asm volatile("cli; hlt");
    }
    tasks[current_task].entry();
    nova::log(nova::LogLevel::ERROR, "Kernel task returned unexpectedly");
    for (;;) asm volatile("cli; hlt");
}
