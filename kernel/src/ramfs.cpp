#include "ramfs.hpp"

#include <cstddef>

namespace {

constexpr std::size_t max_files = nova::ramfs::max_nodes;

struct File {
    char name[nova::ramfs::max_name_length + 1];
    char contents[nova::ramfs::max_file_size + 1];
    nova::ramfs::NodeId parent;
    bool used;
    bool directory;
};

File files[max_files]{};
bool ready = false;

std::size_t length(const char *text) {
    if (text == nullptr) return 0;
    std::size_t result = 0;
    while (text[result] != '\0') ++result;
    return result;
}

bool equal(const char *left, const char *right) {
    if (left == nullptr || right == nullptr) return false;
    while (*left != '\0' && *left == *right) {
        ++left;
        ++right;
    }
    return *left == *right;
}

std::size_t find_child(const char *name, nova::ramfs::NodeId parent) {
    if (name == nullptr || parent >= max_files || !files[parent].used ||
        !files[parent].directory) return max_files;
    for (std::size_t i = 0; i < max_files; ++i) {
        if (files[i].used && files[i].parent == parent &&
            equal(files[i].name, name)) return i;
    }
    return max_files;
}

bool valid_name(const char *name) {
    const std::size_t size = length(name);
    if (size == 0 || size > nova::ramfs::max_name_length) return false;
    if (equal(name, ".") || equal(name, "..")) return false;
    for (std::size_t i = 0; i < size; ++i) {
        if (name[i] == ' ' || name[i] == '/' || name[i] == '\\') return false;
    }
    return true;
}

std::size_t free_slot() {
    for (std::size_t i = 0; i < max_files; ++i) {
        if (!files[i].used) return i;
    }
    return max_files;
}

}

namespace nova::ramfs {

bool initialize() {
    if (ready) return false;
    for (auto &file : files) file = {};
    ready = true;
    files[nova::ramfs::root_directory].used = true;
    files[nova::ramfs::root_directory].directory = true;
    files[nova::ramfs::root_directory].parent = nova::ramfs::root_directory;
    files[nova::ramfs::root_directory].name[0] = '/';
    files[nova::ramfs::root_directory].name[1] = '\0';
    const char welcome[] = "NOVA RAM filesystem is online.";
    return write("welcome.txt", welcome, root_directory);
}

bool create(const char *name, NodeId parent) {
    if (!ready || !valid_name(name) || parent >= max_files ||
        !files[parent].used || !files[parent].directory) return false;
    const std::size_t existing = find_child(name, parent);
    if (existing != max_files) return !files[existing].directory;
    const std::size_t slot = free_slot();
    if (slot == max_files) return false;
    std::size_t i = 0;
    while (name[i] != '\0') {
        files[slot].name[i] = name[i];
        ++i;
    }
    files[slot].name[i] = '\0';
    files[slot].parent = parent;
    files[slot].contents[0] = '\0';
    files[slot].used = true;
    return true;
}

bool create_directory(const char *name, NodeId parent) {
    if (!ready || !valid_name(name) || parent >= max_files ||
        !files[parent].used || !files[parent].directory) return false;
    const std::size_t existing = find_child(name, parent);
    if (existing != max_files) return files[existing].directory;
    const std::size_t slot = free_slot();
    if (slot == max_files) return false;
    std::size_t i = 0;
    while (name[i] != '\0') {
        files[slot].name[i] = name[i];
        ++i;
    }
    files[slot].name[i] = '\0';
    files[slot].parent = parent;
    files[slot].used = true;
    files[slot].directory = true;
    return true;
}

bool write(const char *name, const char *contents, NodeId parent) {
    if (!ready || !valid_name(name) || contents == nullptr ||
        length(contents) > max_file_size) {
        return false;
    }
    if (!create(name, parent)) return false;
    const std::size_t slot = find_child(name, parent);
    std::size_t i = 0;
    while (contents[i] != '\0') {
        files[slot].contents[i] = contents[i];
        ++i;
    }
    files[slot].contents[i] = '\0';
    return true;
}

bool rename(const char *old_name, const char *new_name, NodeId parent) {
    if (!ready || !valid_name(old_name) || !valid_name(new_name)) return false;
    const std::size_t source = find_child(old_name, parent);
    if (source == max_files) return false;
    const std::size_t destination = find_child(new_name, parent);
    if (destination == source) return true;
    if (destination != max_files) return false;

    std::size_t i = 0;
    while (new_name[i] != '\0') {
        files[source].name[i] = new_name[i];
        ++i;
    }
    files[source].name[i] = '\0';
    return true;
}

bool remove(const char *name, NodeId parent) {
    const std::size_t slot = ready ? find_child(name, parent) : max_files;
    if (slot == max_files) return false;
    if (files[slot].directory) {
        for (const auto &file : files) {
            if (file.used && file.parent == slot) return false;
        }
    }
    files[slot] = {};
    return true;
}

const char *read(const char *name, NodeId parent) {
    const std::size_t slot = ready ? find_child(name, parent) : max_files;
    return slot == max_files || files[slot].directory ? nullptr
                                                       : files[slot].contents;
}

std::size_t child_count(NodeId parent) {
    if (!ready || parent >= max_files || !files[parent].used ||
        !files[parent].directory) return 0;
    std::size_t count = 0;
    for (std::size_t i = 0; i < max_files; ++i) {
        const auto &file = files[i];
        if (file.used && file.parent == parent &&
            !(parent == root_directory && i == root_directory)) ++count;
    }
    return count;
}

std::size_t used_node_count() {
    if (!ready) return 0;
    std::size_t count = 0;
    for (const auto &file : files) {
        if (file.used) ++count;
    }
    return count;
}

std::size_t used_content_bytes() {
    if (!ready) return 0;
    std::size_t count = 0;
    for (const auto &file : files) {
        if (!file.used || file.directory) continue;
        count += length(file.contents);
    }
    return count;
}

const char *name_at(std::size_t index, NodeId parent) {
    if (!ready || parent >= max_files || !files[parent].used ||
        !files[parent].directory) return nullptr;
    for (std::size_t i = 0; i < max_files; ++i) {
        const auto &file = files[i];
        if (!file.used || file.parent != parent ||
            (parent == root_directory && i == root_directory)) continue;
        if (index == 0) return file.name;
        --index;
    }
    return nullptr;
}

bool is_directory(const char *name, NodeId parent) {
    const std::size_t slot = ready ? find_child(name, parent) : max_files;
    return slot != max_files && files[slot].directory;
}

bool change_directory(const char *name, NodeId current, NodeId *result) {
    if (result == nullptr) return false;
    const std::size_t slot = find_child(name, current);
    if (slot == max_files || !files[slot].directory) return false;
    *result = static_cast<NodeId>(slot);
    return true;
}

bool change_directory_path(const char *path, NodeId current, NodeId *result) {
    if (!ready || path == nullptr || result == nullptr ||
        current >= max_files || !files[current].used ||
        !files[current].directory) return false;

    NodeId node = path[0] == '/' ? root_directory : current;
    const char *position = path;
    while (*position != '\0') {
        while (*position == '/') ++position;
        if (*position == '\0') break;

        char component[max_name_length + 1]{};
        std::size_t length = 0;
        while (position[length] != '\0' && position[length] != '/') {
            if (length == max_name_length) return false;
            component[length] = position[length];
            ++length;
        }
        component[length] = '\0';
        position += length;

        if (equal(component, ".")) continue;
        if (equal(component, "..")) {
            node = files[node].parent;
            continue;
        }

        const std::size_t child = find_child(component, node);
        if (child == max_files || !files[child].directory) return false;
        node = static_cast<NodeId>(child);
    }

    *result = node;
    return true;
}

bool parent_directory(NodeId current, NodeId *result) {
    if (!ready || current >= max_files || !files[current].used ||
        !files[current].directory || result == nullptr) return false;
    *result = files[current].parent;
    return true;
}

bool current_path(NodeId current, char *output, std::size_t capacity) {
    if (!ready || output == nullptr || capacity < 2 || current >= max_files ||
        !files[current].used || !files[current].directory) return false;
    NodeId components[max_files];
    std::size_t count = 0;
    NodeId node = current;
    while (node != root_directory && count < max_files) {
        components[count++] = node;
        node = files[node].parent;
    }
    if (node != root_directory) return false;
    std::size_t position = 0;
    output[position++] = '/';
    while (count != 0) {
        const char *name = files[components[--count]].name;
        for (std::size_t i = 0; name[i] != '\0'; ++i) {
            if (position + 1 >= capacity) return false;
            output[position++] = name[i];
        }
        if (count != 0) {
            if (position + 1 >= capacity) return false;
            output[position++] = '/';
        }
    }
    output[position] = '\0';
    return true;
}

}
