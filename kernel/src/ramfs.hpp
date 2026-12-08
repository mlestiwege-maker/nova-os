#ifndef NOVA_RAMFS_HPP
#define NOVA_RAMFS_HPP

#include <cstddef>

namespace nova::ramfs {

using NodeId = unsigned char;
constexpr NodeId root_directory = 0;
constexpr std::size_t max_nodes = 32;
constexpr std::size_t max_name_length = 31;
constexpr std::size_t max_file_size = 255;
constexpr std::size_t max_content_bytes = (max_nodes - 1) * max_file_size;

bool initialize();
bool create(const char *name, NodeId parent);
bool create_directory(const char *name, NodeId parent);
bool write(const char *name, const char *contents, NodeId parent);
bool rename(const char *old_name, const char *new_name, NodeId parent);
bool remove(const char *name, NodeId parent);
const char *read(const char *name, NodeId parent);
std::size_t child_count(NodeId parent);
std::size_t used_node_count();
std::size_t used_content_bytes();
const char *name_at(std::size_t index, NodeId parent);
bool is_directory(const char *name, NodeId parent);
bool change_directory(const char *name, NodeId current, NodeId *result);
bool change_directory_path(const char *path, NodeId current, NodeId *result);
bool parent_directory(NodeId current, NodeId *result);
bool current_path(NodeId current, char *output, std::size_t capacity);

}

#endif
