#include "console.hpp"

#include "interrupts.hpp"
#include "logger.hpp"
#include "pmm.hpp"
#include "ramfs.hpp"
#include "compositor.hpp"
#include "keyboard.hpp"
#include "ata.hpp"
#include "fat32.hpp"
#include "mouse.hpp"

#include <cstddef>
#include <cstdint>

namespace {

bool equal(const char *left, const char *right) {
    while (*left != '\0' && *left == *right) {
        ++left;
        ++right;
    }
    return *left == *right;
}

char lower_ascii(char value) {
    return value >= 'A' && value <= 'Z'
        ? static_cast<char>(value - 'A' + 'a') : value;
}

bool equal_ignore_case(const char *left, const char *right) {
    if (left == nullptr || right == nullptr) return false;
    while (*left != '\0' && lower_ascii(*left) == lower_ascii(*right)) {
        ++left;
        ++right;
    }
    return *left == '\0' && *right == '\0';
}

void append_decimal(char *buffer, std::size_t *position,
                    std::uint64_t value) {
    char digits[20];
    std::size_t count = 0;
    do {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0 && count < sizeof(digits));
    while (count != 0) buffer[(*position)++] = digits[--count];
    buffer[*position] = '\0';
}

char key_from_scancode(std::uint8_t code, bool shifted, bool caps_lock) {
    static constexpr char plain[58] = {
        0, 27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=',
        '\b', '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[',
        ']', '\n', 0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';',
        '\'', '`', 0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.',
        '/', 0, '*', 0, ' '
    };
    static constexpr char shifted_keys[58] = {
        0, 27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+',
        '\b', '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{',
        '}', '\n', 0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':',
        '"', '~', 0, '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>',
        '?', 0, '*', 0, ' '
    };
    if (code >= 58) return 0;
    char value = (shifted ? shifted_keys : plain)[code];
    if (value >= 'a' && value <= 'z' && caps_lock != shifted) {
        value = static_cast<char>(value - 'a' + 'A');
    }
    return value;
}

bool shift_down = false;
bool caps_lock = false;
nova::console::InputSink input_sink = nullptr;
nova::console::PromptSink prompt_sink = nullptr;
nova::console::KeySink key_sink = nullptr;
nova::console::MouseSink mouse_sink = nullptr;
nova::console::RefreshSink refresh_sink = nullptr;
nova::console::ClearSink clear_sink = nullptr;

bool read_key(char *character) {
    std::uint8_t code;
    if (!nova::keyboard::read_scancode(&code)) return false;
    static bool extended = false;
    if (code == 0xE0) {
        extended = true;
        return false;
    }
    if (extended) {
        extended = false;
        if ((code & 0x80U) != 0) return false;
        switch (code) {
            case 0x4B: *character = 1; return true; // Left
            case 0x4D: *character = 2; return true; // Right
            case 0x47: *character = 3; return true; // Home
            case 0x4F: *character = 4; return true; // End
            case 0x48: *character = 5; return true; // Up
            case 0x50: *character = 6; return true; // Down
            case 0x53: *character = 7; return true; // Delete
            default: return false;
        }
    }
    if (code == 0x3C) {
        *character = 8; // F2
        return true;
    }
    if (code == 0x2A || code == 0x36) {
        shift_down = true;
        return false;
    }
    if (code == 0xAA || code == 0xB6) {
        shift_down = false;
        return false;
    }
    if (code == 0x3A) {
        caps_lock = !caps_lock;
        return false;
    }
    if ((code & 0x80U) != 0) return false;
    *character = key_from_scancode(code, shift_down, caps_lock);
    return *character != 0;
}

void fat_entry_log(const nova::fat32::FileInfo *entry) {
    if (entry == nullptr) return;
    if (!entry->directory) {
        nova::log(nova::LogLevel::INFO, entry->name);
        return;
    }
    char label[262] = "[DIR] ";
    std::size_t i = 0;
    while (entry->name[i] != '\0' && i < 255) {
        label[6 + i] = entry->name[i];
        ++i;
    }
    label[6 + i] = '\0';
    nova::log(nova::LogLevel::INFO, label);
}

void ramfs_tree(nova::ramfs::NodeId directory) {
    struct Frame {
        nova::ramfs::NodeId directory;
        std::size_t next_child;
        std::size_t child_count;
        std::size_t depth;
    };
    Frame stack[nova::ramfs::max_nodes]{};
    std::size_t top = 1;
    stack[0] = {directory, 0, nova::ramfs::child_count(directory), 0};
    nova::log(nova::LogLevel::INFO, ".");

    while (top != 0) {
        Frame &frame = stack[top - 1];
        if (frame.next_child >= frame.child_count) {
            --top;
            continue;
        }
        const std::size_t index = frame.next_child++;
        const char *name = nova::ramfs::name_at(index, frame.directory);
        if (name == nullptr) continue;
        const bool is_directory =
            nova::ramfs::is_directory(name, frame.directory);
        char line[112]{};
        std::size_t position = 0;
        for (std::size_t i = 0; i < frame.depth && position + 2 < sizeof(line);
             ++i) {
            line[position++] = '|';
            line[position++] = ' ';
        }
        const char *kind = is_directory ? "[DIR] " : "[FILE] ";
        for (std::size_t i = 0; kind[i] != '\0' && position + 1 < sizeof(line);
             ++i)
            line[position++] = kind[i];
        for (std::size_t i = 0; name[i] != '\0' && position + 1 < sizeof(line);
             ++i)
            line[position++] = name[i];
        line[position] = '\0';
        nova::log(nova::LogLevel::INFO, line);

        if (is_directory && top < nova::ramfs::max_nodes) {
            nova::ramfs::NodeId child;
            if (nova::ramfs::change_directory(name, frame.directory, &child)) {
                stack[top++] = {child, 0, nova::ramfs::child_count(child),
                                frame.depth + 1};
            }
        }
    }
}

bool ramfs_find_name(nova::ramfs::NodeId directory, const char *wanted) {
    struct Frame {
        nova::ramfs::NodeId directory;
        std::size_t next_child;
        std::size_t child_count;
    };
    Frame stack[nova::ramfs::max_nodes]{};
    std::size_t top = 1;
    stack[0] = {directory, 0, nova::ramfs::child_count(directory)};
    bool found = false;

    while (top != 0) {
        Frame &frame = stack[top - 1];
        if (frame.next_child >= frame.child_count) {
            --top;
            continue;
        }
        const std::size_t index = frame.next_child++;
        const char *name = nova::ramfs::name_at(index, frame.directory);
        if (name == nullptr) continue;
        const bool is_directory =
            nova::ramfs::is_directory(name, frame.directory);
        if (equal_ignore_case(name, wanted)) {
            char path[128]{};
            if (!nova::ramfs::current_path(frame.directory, path, sizeof(path))) {
                path[0] = '.';
                path[1] = '\0';
            }
            char result[176] = "[FILE] ";
            if (is_directory) {
                result[1] = 'D';
                result[2] = 'I';
                result[3] = 'R';
            }
            std::size_t position = 7;
            for (std::size_t i = 0; path[i] != '\0' &&
                 position + 1 < sizeof(result); ++i)
                result[position++] = path[i];
            if (!(path[0] == '/' && path[1] == '\0') &&
                position + 1 < sizeof(result))
                result[position++] = '/';
            else if (position + 1 < sizeof(result) && position == 8)
                result[position++] = '/';
            for (std::size_t i = 0; name[i] != '\0' &&
                 position + 1 < sizeof(result); ++i)
                result[position++] = name[i];
            result[position] = '\0';
            nova::log(nova::LogLevel::INFO, result);
            found = true;
        }
        if (is_directory && top < nova::ramfs::max_nodes) {
            nova::ramfs::NodeId child;
            if (nova::ramfs::change_directory(name, frame.directory, &child))
                stack[top++] = {child, 0, nova::ramfs::child_count(child)};
        }
    }
    return found;
}

void append_text(char *buffer, std::size_t *position, const char *text) {
    for (std::size_t i = 0; text[i] != '\0'; ++i)
        buffer[(*position)++] = text[i];
    buffer[*position] = '\0';
}

void execute(char *line, nova::ramfs::NodeId *current_directory,
             char history[][80], std::size_t history_count,
             std::size_t history_next) {
    char *command = line;
    while (*command == ' ') ++command;
    char *argument = command;
    while (*argument != '\0' && *argument != ' ') ++argument;
    if (*argument == ' ') {
        *argument++ = '\0';
        while (*argument == ' ') ++argument;
    }

    char *value = argument;
    while (*value != '\0' && *value != ' ') ++value;
    if (*value == ' ') {
        *value++ = '\0';
        while (*value == ' ') ++value;
    }

    if (equal(command, "help")) {
        nova::log(nova::LogLevel::INFO,
                  "Commands: help clear echo history version mem uptime df tree find stat wc disk mount diskls diskcat diskwrite ls cd pwd mkdir rmdir cat touch write append cp mv rm");
    } else if (equal(command, "clear")) {
        if (argument[0] != '\0') {
            nova::log(nova::LogLevel::WARNING, "Usage: clear");
        } else if (clear_sink != nullptr) {
            clear_sink();
        }
    } else if (equal(command, "echo")) {
        char message[80]{};
        std::size_t position = 0;
        for (std::size_t i = 0; argument[i] != '\0' && position + 1 < sizeof(message); ++i)
            message[position++] = argument[i];
        if (value[0] != '\0' && position + 1 < sizeof(message))
            message[position++] = ' ';
        for (std::size_t i = 0; value[i] != '\0' && position + 1 < sizeof(message); ++i)
            message[position++] = value[i];
        message[position] = '\0';
        nova::log(nova::LogLevel::INFO, message);
    } else if (equal(command, "history")) {
        if (history_count == 0) {
            nova::log(nova::LogLevel::INFO, "(no commands yet)");
        } else {
            const std::size_t first =
                (history_next + 8 - history_count) % 8;
            for (std::size_t i = 0; i < history_count; ++i) {
                char line_number[88] = "[";
                std::size_t position = 1;
                append_decimal(line_number, &position, i + 1);
                line_number[position++] = ']';
                line_number[position++] = ' ';
                for (std::size_t j = 0; history[(first + i) % 8][j] != '\0' &&
                     position + 1 < sizeof(line_number); ++j)
                    line_number[position++] = history[(first + i) % 8][j];
                line_number[position] = '\0';
                nova::log(nova::LogLevel::INFO, line_number);
            }
        }
    } else if (equal(command, "df")) {
        const std::size_t nodes_used = nova::ramfs::used_node_count();
        const std::size_t content_used = nova::ramfs::used_content_bytes();
        char nodes[80]{};
        std::size_t position = 0;
        append_text(nodes, &position, "RAMFS nodes used/free: ");
        append_decimal(nodes, &position, nodes_used);
        nodes[position++] = '/';
        append_decimal(nodes, &position, nova::ramfs::max_nodes);
        append_text(nodes, &position, " (");
        append_decimal(nodes, &position,
                       nova::ramfs::max_nodes - nodes_used);
        append_text(nodes, &position, " free)");
        nova::log(nova::LogLevel::INFO, nodes);

        char content[80]{};
        position = 0;
        append_text(content, &position, "RAMFS content bytes used/capacity: ");
        append_decimal(content, &position, content_used);
        content[position++] = '/';
        append_decimal(content, &position, nova::ramfs::max_content_bytes);
        content[position] = '\0';
        nova::log(nova::LogLevel::INFO, content);
    } else if (equal(command, "tree")) {
        if (nova::ramfs::child_count(*current_directory) == 0)
            nova::log(nova::LogLevel::INFO, "(empty)");
        else
            ramfs_tree(*current_directory);
    } else if (equal(command, "find")) {
        if (argument[0] == '\0') {
            nova::log(nova::LogLevel::WARNING, "Usage: find <name>");
        } else if (!ramfs_find_name(*current_directory, argument)) {
            nova::log(nova::LogLevel::INFO, "No matching item found");
        }
    } else if (equal(command, "stat")) {
        if (argument[0] == '\0') {
            nova::log(nova::LogLevel::WARNING, "Usage: stat <name>");
        } else if (nova::ramfs::is_directory(argument, *current_directory)) {
            nova::ramfs::NodeId directory;
            char result[80] = "Directory ";
            std::size_t position = 10;
            for (std::size_t i = 0; argument[i] != '\0' &&
                 position + 1 < sizeof(result); ++i)
                result[position++] = argument[i];
            result[position++] = ' ';
            result[position] = '\0';
            if (nova::ramfs::change_directory(argument, *current_directory,
                                               &directory)) {
                append_text(result, &position, "entries=");
                append_decimal(result, &position,
                               nova::ramfs::child_count(directory));
                nova::log(nova::LogLevel::INFO, result);
            }
        } else {
            const char *contents =
                nova::ramfs::read(argument, *current_directory);
            if (contents == nullptr) {
                nova::log(nova::LogLevel::WARNING, "Item not found");
            } else {
                std::size_t bytes = 0;
                while (contents[bytes] != '\0') ++bytes;
                char result[80] = "File ";
                std::size_t position = 5;
                for (std::size_t i = 0; argument[i] != '\0' &&
                     position + 1 < sizeof(result); ++i)
                    result[position++] = argument[i];
                result[position++] = ' ';
                result[position] = '\0';
                append_text(result, &position, "bytes=");
                append_decimal(result, &position, bytes);
                nova::log(nova::LogLevel::INFO, result);
            }
        }
    } else if (equal(command, "wc")) {
        const char *contents = nova::ramfs::read(argument, *current_directory);
        if (contents == nullptr) {
            nova::log(nova::LogLevel::WARNING, "File not found");
        } else {
            std::size_t bytes = 0;
            std::size_t lines = 0;
            std::size_t words = 0;
            bool in_word = false;
            while (contents[bytes] != '\0') {
                const char character = contents[bytes++];
                if (character == '\n') ++lines;
                const bool whitespace = character == ' ' ||
                    character == '\t' || character == '\n' ||
                    character == '\r';
                if (whitespace) {
                    in_word = false;
                } else if (!in_word) {
                    ++words;
                    in_word = true;
                }
            }
            char result[80] = "bytes=";
            std::size_t position = 6;
            append_decimal(result, &position, bytes);
            append_text(result, &position, " lines=");
            append_decimal(result, &position, lines);
            append_text(result, &position, " words=");
            append_decimal(result, &position, words);
            nova::log(nova::LogLevel::INFO, result);
        }
    } else if (equal(command, "version")) {
        nova::log(nova::LogLevel::INFO,
                  "NOVA-OS 0.1.0 x86_64 monolithic kernel");
    } else if (equal(command, "mem")) {
        char message[80] = "Physical pages: total ";
        std::size_t position = 22;
        append_decimal(message, &position, nova::pmm::total_page_count());
        const char free_text[] = ", free ";
        for (std::size_t i = 0; free_text[i] != '\0'; ++i) {
            message[position++] = free_text[i];
        }
        message[position] = '\0';
        append_decimal(message, &position, nova::pmm::free_page_count());
        nova::log(nova::LogLevel::INFO, message);
    } else if (equal(command, "uptime")) {
        char message[48] = "Uptime seconds: ";
        std::size_t position = 16;
        append_decimal(message, &position, nova::timer_ticks() / 100);
        nova::log(nova::LogLevel::INFO, message);
    } else if (equal(command, "disk")) {
        bool found = false;
        for (unsigned index = 0; index < 2; ++index) {
            nova::ata::DeviceInfo info{};
            if (!nova::ata::device_info(index, &info)) continue;
            found = true;
            nova::log(nova::LogLevel::INFO, info.model);
            char capacity[64] = "ATA sectors: ";
            std::size_t position = 13;
            append_decimal(capacity, &position, info.sector_count);
            nova::log(nova::LogLevel::INFO, capacity);
            alignas(2) std::uint8_t sector[512];
            const bool readable = nova::ata::read_sector(index, 0, sector);
            nova::log(readable ? nova::LogLevel::INFO : nova::LogLevel::WARNING,
                      readable ? "Sector zero read successfully"
                               : "Sector read failed");
        }
        if (!found) nova::log(nova::LogLevel::WARNING, "No ATA disk detected");
    } else if (equal(command, "mount")) {
        bool mounted = false;
        for (unsigned index = 0; index < 2; ++index) {
            if (nova::fat32::mount(index)) {
                mounted = true;
                break;
            }
        }
        nova::log(mounted ? nova::LogLevel::INFO : nova::LogLevel::WARNING,
                  mounted ? "FAT32 volume mounted"
                          : "No supported FAT32 volume found");
    } else if (equal(command, "diskls")) {
        const bool listed = nova::fat32::list_directory(argument, fat_entry_log);
        if (!listed) nova::log(nova::LogLevel::WARNING, "Mount a FAT32 volume first");
    } else if (equal(command, "diskcat")) {
        nova::fat32::FileInfo info{};
        if (!nova::fat32::find_file(argument, &info)) {
            nova::log(nova::LogLevel::WARNING, "File not found");
        } else if (info.size > 16384) {
            nova::log(nova::LogLevel::WARNING, "File display limit is 16384 bytes");
        } else if (info.size == 0) {
            nova::log(nova::LogLevel::INFO, "(empty file)");
        } else {
            alignas(2) std::uint8_t data[512];
            std::uint32_t offset = 0;
            while (offset < info.size) {
                std::size_t amount = 0;
                if (!nova::fat32::read_file_chunk(&info, offset, data,
                                                   sizeof(data), &amount) ||
                    amount == 0) {
                    nova::log(nova::LogLevel::ERROR, "FAT32 read failed");
                    break;
                }
                for (std::size_t start = 0; start < amount; start += 72) {
                    char text[73];
                    std::size_t count = amount - start;
                    if (count > 72) count = 72;
                    for (std::size_t i = 0; i < count; ++i) {
                        const std::uint8_t byte = data[start + i];
                        text[i] = byte >= 32 && byte <= 126
                            ? static_cast<char>(byte) : ' ';
                    }
                    text[count] = '\0';
                    nova::log(nova::LogLevel::INFO, text);
                }
                offset += static_cast<std::uint32_t>(amount);
            }
        }
    } else if (equal(command, "diskwrite")) {
        nova::fat32::FileInfo info{};
        std::size_t length = 0;
        while (value[length] != '\0') ++length;
        if (!nova::fat32::find_file(argument, &info)) {
            nova::log(nova::LogLevel::WARNING, "File not found");
        } else if (length != info.size) {
            nova::log(nova::LogLevel::WARNING,
                      "Replacement must match the existing file size");
        } else if (!nova::fat32::write_file_exact(&info, value, length)) {
            nova::log(nova::LogLevel::ERROR, "FAT32 write failed");
        } else {
            nova::log(nova::LogLevel::INFO, "FAT32 file updated");
        }
    } else if (equal(command, "ls")) {
        const std::size_t count = nova::ramfs::child_count(*current_directory);
        if (count == 0) nova::log(nova::LogLevel::INFO, "(empty)");
        for (std::size_t i = 0; i < count; ++i) {
            const char *name = nova::ramfs::name_at(i, *current_directory);
            if (nova::ramfs::is_directory(name, *current_directory)) {
                char label[40] = "[DIR] ";
                std::size_t j = 6;
                while (name[j - 6] != '\0') {
                    label[j] = name[j - 6];
                    ++j;
                }
                label[j] = '\0';
                nova::log(nova::LogLevel::INFO, label);
            } else {
                nova::log(nova::LogLevel::INFO, name);
            }
        }
    } else if (equal(command, "mkdir")) {
        const bool created = nova::ramfs::create_directory(argument, *current_directory);
        nova::log(created ? nova::LogLevel::INFO : nova::LogLevel::WARNING,
                  created ? "Directory ready" : "Cannot create directory");
    } else if (equal(command, "rmdir")) {
        if (!nova::ramfs::is_directory(argument, *current_directory)) {
            nova::log(nova::LogLevel::WARNING, "Directory not found");
        } else {
            const bool removed =
                nova::ramfs::remove(argument, *current_directory);
            nova::log(removed ? nova::LogLevel::INFO : nova::LogLevel::WARNING,
                      removed ? "Empty directory removed"
                              : "Directory is not empty");
        }
    } else if (equal(command, "mv")) {
        if (argument[0] == '\0' || value[0] == '\0') {
            nova::log(nova::LogLevel::WARNING, "Usage: mv <old-name> <new-name>");
        } else {
            const bool moved = nova::ramfs::rename(
                argument, value, *current_directory);
            nova::log(moved ? nova::LogLevel::INFO : nova::LogLevel::WARNING,
                      moved ? "Item renamed"
                            : "Rename failed (check names or destination)");
        }
    } else if (equal(command, "cp")) {
        const char *contents = nova::ramfs::read(argument, *current_directory);
        if (argument[0] == '\0' || value[0] == '\0') {
            nova::log(nova::LogLevel::WARNING, "Usage: cp <source> <destination>");
        } else if (contents == nullptr) {
            nova::log(nova::LogLevel::WARNING, "Source file not found");
        } else if (!nova::ramfs::write(value, contents, *current_directory)) {
            nova::log(nova::LogLevel::WARNING,
                      "Copy failed (destination invalid or RAMFS full)");
        } else {
            nova::log(nova::LogLevel::INFO, "File copied");
        }
    } else if (equal(command, "cd")) {
        nova::ramfs::NodeId next = *current_directory;
        bool changed = false;
        if (argument[0] == '\0') {
            next = nova::ramfs::root_directory;
            changed = true;
        } else {
            changed = nova::ramfs::change_directory_path(
                argument, *current_directory, &next);
        }
        if (changed) *current_directory = next;
        else nova::log(nova::LogLevel::WARNING,
                       "Path not found or not a directory");
    } else if (equal(command, "pwd")) {
        char path[128];
        const bool available = nova::ramfs::current_path(
            *current_directory, path, sizeof(path));
        nova::log(available ? nova::LogLevel::INFO : nova::LogLevel::ERROR,
                  available ? path : "Path unavailable");
    } else if (equal(command, "cat")) {
        const char *contents = nova::ramfs::read(argument, *current_directory);
        if (contents == nullptr) {
            nova::log(nova::LogLevel::WARNING, "File not found");
        } else if (contents[0] == '\0') {
            nova::log(nova::LogLevel::INFO, "(empty file)");
        } else {
            std::size_t offset = 0;
            while (contents[offset] != '\0') {
                if (contents[offset] == '\n') {
                    nova::log(nova::LogLevel::INFO, "");
                    ++offset;
                    continue;
                }
                char line[73]{};
                std::size_t count = 0;
                while (contents[offset] != '\0' && contents[offset] != '\n' &&
                       count < sizeof(line) - 1) {
                    line[count++] = contents[offset++];
                }
                line[count] = '\0';
                nova::log(nova::LogLevel::INFO, line);
                if (contents[offset] == '\n') ++offset;
            }
        }
    } else if (equal(command, "touch")) {
        const bool created = nova::ramfs::create(argument, *current_directory);
        nova::log(created ? nova::LogLevel::INFO : nova::LogLevel::WARNING,
                  created ? "File ready" : "Cannot create file");
    } else if (equal(command, "write")) {
        const bool written = nova::ramfs::write(argument, value, *current_directory);
        nova::log(written ? nova::LogLevel::INFO : nova::LogLevel::WARNING,
                  written ? "File written"
                          : "Write failed (check name and 255-byte limit)");
    } else if (equal(command, "append")) {
        const char *existing = nova::ramfs::read(argument, *current_directory);
        if (existing == nullptr) {
            nova::log(nova::LogLevel::WARNING, "File not found");
        } else {
            std::size_t existing_length = 0;
            std::size_t append_length = 0;
            while (existing[existing_length] != '\0') ++existing_length;
            while (value[append_length] != '\0') ++append_length;
            if (existing_length + append_length > nova::ramfs::max_file_size) {
                nova::log(nova::LogLevel::WARNING,
                          "Append failed; file limit is 255 bytes");
            } else {
                char combined[nova::ramfs::max_file_size + 1]{};
                for (std::size_t i = 0; i < existing_length; ++i)
                    combined[i] = existing[i];
                for (std::size_t i = 0; i < append_length; ++i)
                    combined[existing_length + i] = value[i];
                combined[existing_length + append_length] = '\0';
                const bool written = nova::ramfs::write(
                    argument, combined, *current_directory);
                nova::log(written ? nova::LogLevel::INFO
                                  : nova::LogLevel::WARNING,
                          written ? "Text appended"
                                  : "Append failed");
            }
        }
    } else if (equal(command, "rm")) {
        const bool is_directory =
            nova::ramfs::is_directory(argument, *current_directory);
        const bool removed = !is_directory &&
            nova::ramfs::remove(argument, *current_directory);
        nova::log(removed ? nova::LogLevel::INFO : nova::LogLevel::WARNING,
                  removed ? "File removed"
                          : is_directory ? "Use rmdir for directories"
                                         : "File not found");
    } else if (*command == '\0') {
        return;
    } else {
        nova::log(nova::LogLevel::WARNING, "Unknown command. Type help.");
    }
}

}

namespace nova::console {

void set_input_sink(InputSink sink) {
    input_sink = sink;
}

void set_prompt_sink(PromptSink sink) {
    prompt_sink = sink;
}

void set_key_sink(KeySink sink) {
    key_sink = sink;
}

void set_mouse_sink(MouseSink sink) {
    mouse_sink = sink;
}

void set_refresh_sink(RefreshSink sink) {
    refresh_sink = sink;
}

void set_clear_sink(ClearSink sink) {
    clear_sink = sink;
}

void update_prompt(nova::ramfs::NodeId directory) {
    if (prompt_sink == nullptr) return;
    char path[128] = "/";
    if (!nova::ramfs::current_path(directory, path, sizeof(path))) {
        path[0] = '/';
        path[1] = '\0';
    }
    prompt_sink(path);
}

void task() {
    constexpr std::size_t history_capacity = 8;
    char command[80]{};
    char history[history_capacity][80]{};
    char history_draft[80]{};
    std::size_t length = 0;
    std::size_t cursor = 0;
    std::size_t history_count = 0;
    std::size_t history_next = 0;
    std::size_t history_offset = 0;
    bool browsing_history = false;
    nova::ramfs::NodeId current_directory = nova::ramfs::root_directory;
    update_prompt(current_directory);
    nova::log(nova::LogLevel::INFO, "NOVA kernel console ready; type help");
    nova::log(nova::LogLevel::INFO, "nova>");
    if (input_sink != nullptr) input_sink(command, cursor);
    std::uint64_t last_refresh_tick = nova::timer_ticks();

    for (;;) {
        const std::uint64_t current_tick = nova::timer_ticks();
        if (refresh_sink != nullptr && current_tick - last_refresh_tick >= 100) {
            last_refresh_tick = current_tick;
            refresh_sink();
            nova::compositor::compose();
        }
        nova::mouse::Event mouse_event{};
        while (nova::mouse::read_event(&mouse_event)) {
            if (mouse_sink != nullptr) {
                mouse_sink(mouse_event.dx, mouse_event.dy, mouse_event.buttons);
            }
        }
        char key = 0;
        if (read_key(&key)) {
            if (key_sink != nullptr && key_sink(key)) continue;
            if (key == '\n') {
                command[length] = '\0';
                if (input_sink != nullptr) input_sink("", 0);
                char entered[88] = "nova> ";
                for (std::size_t i = 0; i < length; ++i) {
                    entered[6 + i] = command[i];
                }
                entered[6 + length] = '\0';
                nova::log(nova::LogLevel::INFO, entered);
                if (length != 0) {
                    const std::size_t newest =
                        (history_next + history_capacity - 1) % history_capacity;
                    bool duplicate = history_count != 0;
                    for (std::size_t i = 0; duplicate && i <= length; ++i) {
                        if (history[newest][i] != command[i]) duplicate = false;
                    }
                    if (!duplicate) {
                        for (std::size_t i = 0; i <= length; ++i)
                            history[history_next][i] = command[i];
                        history_next = (history_next + 1) % history_capacity;
                        if (history_count < history_capacity) ++history_count;
                    }
                }
                execute(command, &current_directory, history, history_count,
                        history_next);
                update_prompt(current_directory);
                length = 0;
                cursor = 0;
                command[0] = '\0';
                history_offset = 0;
                browsing_history = false;
                nova::log(nova::LogLevel::INFO, "nova>");
                if (input_sink != nullptr) input_sink(command, cursor);
            } else if (key == 5) {
                if (history_count != 0 && history_offset < history_count) {
                    if (!browsing_history) {
                        for (std::size_t i = 0; i <= length; ++i)
                            history_draft[i] = command[i];
                        browsing_history = true;
                    }
                    ++history_offset;
                    const std::size_t index =
                        (history_next + history_capacity - history_offset) %
                        history_capacity;
                    length = 0;
                    while (history[index][length] != '\0' &&
                           length + 1 < sizeof(command)) {
                        command[length] = history[index][length];
                        ++length;
                    }
                    command[length] = '\0';
                    cursor = length;
                    if (input_sink != nullptr) input_sink(command, cursor);
                }
            } else if (key == 6) {
                if (browsing_history) {
                    if (history_offset > 1) {
                        --history_offset;
                        const std::size_t index =
                            (history_next + history_capacity - history_offset) %
                            history_capacity;
                        length = 0;
                        while (history[index][length] != '\0' &&
                               length + 1 < sizeof(command)) {
                            command[length] = history[index][length];
                            ++length;
                        }
                        command[length] = '\0';
                        cursor = length;
                    } else {
                        browsing_history = false;
                        history_offset = 0;
                        length = 0;
                        while (history_draft[length] != '\0' &&
                               length + 1 < sizeof(command)) {
                            command[length] = history_draft[length];
                            ++length;
                        }
                        command[length] = '\0';
                        cursor = length;
                    }
                    if (input_sink != nullptr) input_sink(command, cursor);
                }
            } else if (key == 1) {
                if (cursor != 0) --cursor;
                if (input_sink != nullptr) input_sink(command, cursor);
            } else if (key == 2) {
                if (cursor < length) ++cursor;
                if (input_sink != nullptr) input_sink(command, cursor);
            } else if (key == 3) {
                cursor = 0;
                if (input_sink != nullptr) input_sink(command, cursor);
            } else if (key == 4) {
                cursor = length;
                if (input_sink != nullptr) input_sink(command, cursor);
            } else if (key == '\b') {
                if (cursor != 0) {
                    for (std::size_t i = cursor - 1; i < length; ++i)
                        command[i] = command[i + 1];
                    --cursor;
                    --length;
                    browsing_history = false;
                    history_offset = 0;
                    if (input_sink != nullptr) input_sink(command, cursor);
                }
            } else if (key == 7) {
                if (cursor < length) {
                    for (std::size_t i = cursor; i < length; ++i)
                        command[i] = command[i + 1];
                    --length;
                    browsing_history = false;
                    history_offset = 0;
                    if (input_sink != nullptr) input_sink(command, cursor);
                }
            } else if (key >= 32 && key <= 126 && length + 1 < sizeof(command)) {
                browsing_history = false;
                history_offset = 0;
                for (std::size_t i = length + 1; i > cursor; --i)
                    command[i] = command[i - 1];
                command[cursor++] = key;
                ++length;
                command[length] = '\0';
                if (input_sink != nullptr) input_sink(command, cursor);
            }
        }
        asm volatile("hlt");
    }
}

}
