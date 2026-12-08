#ifndef NOVA_SCHEDULER_HPP
#define NOVA_SCHEDULER_HPP

#include <cstdint>
#include <cstddef>

namespace nova::scheduler {

using TaskEntry = void (*)();

enum class TaskState { Runnable, Blocked, Finished };

bool initialize();
bool create_kernel_task(TaskEntry entry);
std::size_t kernel_task_count();
[[noreturn]] void start();
std::uint64_t *schedule_from_interrupt(std::uint64_t *interrupted_stack);

}

#endif
