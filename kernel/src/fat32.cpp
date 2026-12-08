#include "fat32.hpp"

#include "ata.hpp"

#include <cstddef>
#include <cstdint>

namespace {

constexpr std::uint32_t fat32_partition_type = 0x0B;
constexpr std::uint32_t fat32_lba_partition_type = 0x0C;
constexpr std::uint32_t eoc_min = 0x0FFFFFF8;
constexpr std::size_t sector_size = 512;

struct Volume {
    bool mounted;
    unsigned device;
    std::uint32_t start_lba;
    std::uint32_t sector_count;
    std::uint32_t fat_start;
    std::uint32_t fat_sectors;
    std::uint32_t data_start;
    std::uint32_t cluster_count;
    std::uint32_t root_cluster;
    std::uint8_t sectors_per_cluster;
};

Volume volume{};
alignas(4) std::uint8_t sector_buffer[sector_size];

std::uint16_t le16(const std::uint8_t *p) {
    return static_cast<std::uint16_t>(p[0] | (static_cast<std::uint16_t>(p[1]) << 8));
}

std::uint32_t le32(const std::uint8_t *p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

bool read_sector(std::uint32_t lba, std::uint8_t *buffer) {
    return volume.device < 2 &&
           nova::ata::read_sector(volume.device, lba, buffer);
}

bool parse_boot_sector(unsigned device, std::uint32_t start,
                       std::uint32_t partition_sectors,
                       const std::uint8_t *boot) {
    const std::uint16_t bytes_per_sector = le16(boot + 11);
    const std::uint8_t sectors_per_cluster = boot[13];
    const std::uint16_t reserved_sectors = le16(boot + 14);
    const std::uint8_t fat_count = boot[16];
    const std::uint16_t root_entries = le16(boot + 17);
    const std::uint16_t fat16_size = le16(boot + 22);
    const std::uint32_t total_sectors = le16(boot + 19) != 0
        ? le16(boot + 19) : le32(boot + 32);
    const std::uint32_t fat32_size = le32(boot + 36);
    const std::uint32_t root_cluster = le32(boot + 44) & 0x0FFFFFFF;

    if (bytes_per_sector != sector_size || sectors_per_cluster == 0 ||
        (sectors_per_cluster & (sectors_per_cluster - 1)) != 0 ||
        sectors_per_cluster > 128 || reserved_sectors == 0 ||
        fat_count == 0 || fat_count > 2 || root_entries != 0 ||
        fat16_size != 0 || fat32_size == 0 || total_sectors == 0 ||
        (partition_sectors != 0 && total_sectors > partition_sectors)) {
        return false;
    }

    const std::uint64_t data_start = static_cast<std::uint64_t>(start) +
        reserved_sectors + static_cast<std::uint64_t>(fat_count) * fat32_size;
    const std::uint64_t volume_end = static_cast<std::uint64_t>(start) + total_sectors;
    if (data_start >= volume_end || volume_end > 0x100000000ULL) return false;
    const std::uint32_t clusters = static_cast<std::uint32_t>(
        (volume_end - data_start) / sectors_per_cluster);
    if (clusters < 1 || root_cluster < 2 || root_cluster >= clusters + 2) return false;

    volume = {true, device, start, total_sectors,
              start + reserved_sectors, fat32_size,
              static_cast<std::uint32_t>(data_start), clusters,
              root_cluster, sectors_per_cluster};
    return true;
}

std::uint32_t next_cluster(std::uint32_t cluster) {
    if (cluster < 2 || cluster >= volume.cluster_count + 2) return 0;
    const std::uint64_t fat_sector = static_cast<std::uint64_t>(volume.fat_start) +
                                     (static_cast<std::uint64_t>(cluster) * 4) / sector_size;
    if (fat_sector >= static_cast<std::uint64_t>(volume.fat_start) + volume.fat_sectors ||
        fat_sector >= 0x100000000ULL ||
        !read_sector(static_cast<std::uint32_t>(fat_sector), sector_buffer)) return 0;
    const std::size_t offset = (cluster * 4) % sector_size;
    const std::uint32_t next = le32(sector_buffer + offset) & 0x0FFFFFFF;
    if (next >= eoc_min) return 0x0FFFFFFF;
    if (next < 2 || next >= volume.cluster_count + 2) return 0;
    return next;
}

std::uint32_t cluster_sector(std::uint32_t cluster) {
    if (cluster < 2 || cluster >= volume.cluster_count + 2) return 0;
    const std::uint64_t lba = static_cast<std::uint64_t>(volume.data_start) +
        static_cast<std::uint64_t>(cluster - 2) * volume.sectors_per_cluster;
    if (lba + volume.sectors_per_cluster >
        static_cast<std::uint64_t>(volume.start_lba) + volume.sector_count ||
        lba >= 0x100000000ULL) return 0;
    return static_cast<std::uint32_t>(lba);
}

char upper_ascii(char value) {
    return value >= 'a' && value <= 'z'
        ? static_cast<char>(value - 'a' + 'A') : value;
}

void make_short_name(const std::uint8_t *raw, char output[256]) {
    std::size_t position = 0;
    std::size_t base_end = 8;
    while (base_end != 0 && raw[base_end - 1] == ' ') --base_end;
    for (std::size_t i = 0; i < base_end; ++i) output[position++] = static_cast<char>(raw[i]);
    std::size_t ext_end = 3;
    while (ext_end != 0 && raw[8 + ext_end - 1] == ' ') --ext_end;
    if (ext_end != 0) {
        output[position++] = '.';
        for (std::size_t i = 0; i < ext_end; ++i) output[position++] = static_cast<char>(raw[8 + i]);
    }
    output[position] = '\0';
}

bool names_equal(const char *left, const char *right) {
    if (left == nullptr || right == nullptr) return false;
    while (*left != '\0' && *right != '\0') {
        if (upper_ascii(*left++) != upper_ascii(*right++)) return false;
    }
    return *left == '\0' && *right == '\0';
}

struct LongName {
    char text[256];
    bool valid;
};

void copy_lfn_chunk(const std::uint8_t *raw, LongName *name) {
    const std::uint8_t ordinal = raw[0] & 0x1F;
    if ((raw[0] & 0x40) != 0) {
        for (char &character : name->text) character = '\0';
        name->valid = ordinal != 0 && ordinal <= 20;
    }
    if (!name->valid || ordinal == 0 || ordinal > 20 || raw[12] != 0 ||
        le16(raw + 26) != 0) {
        name->valid = false;
        return;
    }
    const std::uint8_t offsets[13] = {
        1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30
    };
    const std::size_t base = static_cast<std::size_t>(ordinal - 1) * 13;
    for (std::size_t i = 0; i < 13; ++i) {
        const std::uint16_t codepoint = le16(raw + offsets[i]);
        if (codepoint == 0 || codepoint == 0xFFFF) continue;
        name->text[base + i] = codepoint < 0x80
            ? static_cast<char>(codepoint) : '?';
    }
}

bool parse_entry(const std::uint8_t *entry, nova::fat32::FileInfo *info,
                 const LongName *long_name) {
    if (entry[0] == 0 || entry[0] == 0xE5 ||
        (entry[11] & 0x08) != 0) return false;
    if (entry[11] == 0x0F) return false;
    if (long_name != nullptr && long_name->valid && long_name->text[0] != '\0') {
        std::size_t i = 0;
        while (i < sizeof(info->name) - 1 && long_name->text[i] != '\0') {
            info->name[i] = long_name->text[i];
            ++i;
        }
        info->name[i] = '\0';
    } else {
        make_short_name(entry, info->name);
    }
    if (info->name[0] == '\0') return false;
    info->directory = (entry[11] & 0x10) != 0;
    info->first_cluster = ((le16(entry + 20) << 16) | le16(entry + 26)) & 0x0FFFFFFF;
    info->size = le32(entry + 28);
    return true;
}

template <typename Callback>
bool scan_directory(std::uint32_t start_cluster, Callback callback) {
    std::uint32_t cluster = start_cluster;
    std::uint32_t clusters_seen = 0;
    LongName long_name{};
    while (cluster >= 2 && cluster < volume.cluster_count + 2 &&
           clusters_seen++ < volume.cluster_count) {
        const std::uint32_t first_sector = cluster_sector(cluster);
        if (first_sector == 0) return false;
        for (std::uint32_t sector = 0; sector < volume.sectors_per_cluster; ++sector) {
            if (!read_sector(first_sector + sector, sector_buffer)) return false;
            for (std::size_t offset = 0; offset < sector_size; offset += 32) {
                const std::uint8_t *raw = sector_buffer + offset;
                if (raw[0] == 0) return true;
                if (raw[11] == 0x0F) {
                    copy_lfn_chunk(raw, &long_name);
                    continue;
                }
                nova::fat32::FileInfo info{};
                const bool parsed = parse_entry(raw, &info, &long_name);
                long_name.valid = false;
                if (parsed && !callback(&info)) return true;
            }
        }
        cluster = next_cluster(cluster);
        if (cluster == 0x0FFFFFFF) return true;
        if (cluster == 0) return false;
    }
    return clusters_seen <= volume.cluster_count;
}

struct Lookup {
    const char *name;
    nova::fat32::FileInfo entry;
    bool found;
};

std::uint32_t find_child_cluster(std::uint32_t directory_cluster,
                                 const char *name,
                                 nova::fat32::FileInfo *result) {
    Lookup lookup{name, {}, false};
    const bool scanned = scan_directory(directory_cluster,
        [&lookup](const nova::fat32::FileInfo *entry) {
            if (!names_equal(lookup.name, entry->name)) return true;
            lookup.entry = *entry;
            lookup.found = true;
            return false;
        });
    if (!scanned || !lookup.found || !lookup.entry.directory ||
        lookup.entry.first_cluster < 2) return 0;
    if (result != nullptr) *result = lookup.entry;
    return lookup.entry.first_cluster;
}

bool resolve_directory(const char *path, std::uint32_t *cluster_out) {
    if (path == nullptr || cluster_out == nullptr) return false;
    std::uint32_t stack[64];
    std::size_t depth = 1;
    stack[0] = volume.root_cluster;
    char component[256];
    std::size_t position = 0;
    while (*path != '\0') {
        while (*path == '/') ++path;
        if (*path == '\0') break;
        position = 0;
        while (*path != '\0' && *path != '/') {
            if (position + 1 >= sizeof(component)) return false;
            component[position++] = *path++;
        }
        component[position] = '\0';
        if (names_equal(component, ".")) continue;
        if (names_equal(component, "..")) {
            if (depth > 1) --depth;
            continue;
        }
        if (depth == sizeof(stack) / sizeof(stack[0])) return false;
        const std::uint32_t child = find_child_cluster(stack[depth - 1], component, nullptr);
        if (child == 0) return false;
        stack[depth++] = child;
    }
    *cluster_out = stack[depth - 1];
    return true;
}

bool split_file_path(const char *path, char *parent, std::size_t parent_capacity,
                     char *name, std::size_t name_capacity) {
    if (path == nullptr || *path == '\0') return false;
    std::size_t length = 0;
    while (path[length] != '\0') ++length;
    if (length >= parent_capacity || length >= name_capacity) return false;
    std::size_t slash = length;
    while (slash != 0 && path[slash - 1] != '/') --slash;
    const std::size_t name_start = slash;
    if (name_start == length) return false;
    for (std::size_t i = name_start; i < length; ++i) name[i - name_start] = path[i];
    name[length - name_start] = '\0';
    if (name_start == 0) {
        parent[0] = '\0';
    } else {
        std::size_t parent_len = name_start - 1;
        if (parent_len == 0 && path[0] == '/') {
            parent[0] = '/';
            parent[1] = '\0';
        } else {
            for (std::size_t i = 0; i < parent_len; ++i) parent[i] = path[i];
            parent[parent_len] = '\0';
        }
    }
    return true;
}

}

namespace nova::fat32 {

bool mount(unsigned device_index) {
    volume = {};
    nova::ata::DeviceInfo device{};
    if (!nova::ata::device_info(device_index, &device) || device.sector_count == 0 ||
        !nova::ata::read_sector(device_index, 0, sector_buffer)) return false;

    if (sector_buffer[510] == 0x55 && sector_buffer[511] == 0xAA) {
        for (std::size_t i = 0; i < 4; ++i) {
            const std::uint8_t *partition = sector_buffer + 446 + i * 16;
            const std::uint8_t type = partition[4];
            const std::uint32_t start = le32(partition + 8);
            const std::uint32_t count = le32(partition + 12);
            if ((type == fat32_partition_type || type == fat32_lba_partition_type) &&
                start != 0 && count != 0 &&
                static_cast<std::uint64_t>(start) + count <= device.sector_count &&
                nova::ata::read_sector(device_index, start, sector_buffer) &&
                parse_boot_sector(device_index, start, count, sector_buffer)) {
                return true;
            }
        }
    }
    return parse_boot_sector(device_index, 0,
                             static_cast<std::uint32_t>(device.sector_count),
                             sector_buffer);
}

bool is_mounted() {
    return volume.mounted;
}

bool list_directory(const char *path, EntryVisitor visitor) {
    if (!volume.mounted || visitor == nullptr) return false;
    std::uint32_t cluster;
    if (!resolve_directory(path, &cluster)) return false;
    return scan_directory(cluster, [visitor](const FileInfo *info) {
        if (names_equal(info->name, ".") || names_equal(info->name, "..")) return true;
        visitor(info);
        return true;
    });
}

bool find_file(const char *path, FileInfo *info) {
    if (!volume.mounted || path == nullptr || info == nullptr) return false;
    char parent[256];
    char name[256];
    if (!split_file_path(path, parent, sizeof(parent), name, sizeof(name))) return false;
    std::uint32_t cluster;
    if (!resolve_directory(parent, &cluster)) return false;
    Lookup lookup{name, {}, false};
    const bool scanned = scan_directory(cluster,
        [&lookup](const FileInfo *entry) {
            if (!names_equal(lookup.name, entry->name)) return true;
            lookup.entry = *entry;
            lookup.found = true;
            return false;
        });
    if (!scanned || !lookup.found || lookup.entry.directory) return false;
    *info = lookup.entry;
    return true;
}

bool read_file_chunk(const FileInfo *info, std::uint32_t offset,
                     void *buffer, std::size_t capacity,
                     std::size_t *bytes_read) {
    if (!volume.mounted || info == nullptr || buffer == nullptr || bytes_read == nullptr ||
        info->directory || offset > info->size) return false;
    *bytes_read = 0;
    if (offset == info->size || capacity == 0) return true;
    const std::uint32_t cluster_bytes = volume.sectors_per_cluster * sector_size;
    std::uint32_t cluster = info->first_cluster;
    std::uint32_t cluster_index = offset / cluster_bytes;
    for (std::uint32_t i = 0; i < cluster_index; ++i) {
        cluster = next_cluster(cluster);
        if (cluster < 2 || cluster >= volume.cluster_count + 2) return false;
    }

    auto *destination = static_cast<std::uint8_t *>(buffer);
    std::uint32_t position = offset;
    while (*bytes_read < capacity && position < info->size) {
        const std::uint32_t in_cluster = position % cluster_bytes;
        const std::uint32_t sector_index = in_cluster / sector_size;
        const std::uint32_t in_sector = in_cluster % sector_size;
        const std::uint32_t first_sector = cluster_sector(cluster);
        if (first_sector == 0 || !read_sector(first_sector + sector_index, sector_buffer)) {
            return false;
        }
        std::size_t amount = sector_size - in_sector;
        if (amount > capacity - *bytes_read) amount = capacity - *bytes_read;
        if (amount > info->size - position) amount = info->size - position;
        for (std::size_t i = 0; i < amount; ++i) {
            destination[*bytes_read + i] = sector_buffer[in_sector + i];
        }
        *bytes_read += amount;
        position += static_cast<std::uint32_t>(amount);
        if (position < info->size && position % cluster_bytes == 0) {
            cluster = next_cluster(cluster);
            if (cluster < 2 || cluster >= volume.cluster_count + 2) return false;
        }
    }
    return true;
}

bool write_file_exact(const FileInfo *info, const void *contents,
                      std::size_t length) {
    if (!volume.mounted || info == nullptr || info->directory ||
        length != info->size || (length != 0 && contents == nullptr)) return false;
    if (length == 0) return nova::ata::flush(volume.device);

    const auto *source = static_cast<const std::uint8_t *>(contents);
    const std::uint32_t cluster_bytes = volume.sectors_per_cluster * sector_size;
    std::uint32_t cluster = info->first_cluster;
    std::uint32_t position = 0;
    while (position < info->size) {
        const std::uint32_t in_cluster = position % cluster_bytes;
        const std::uint32_t sector_index = in_cluster / sector_size;
        const std::uint32_t in_sector = in_cluster % sector_size;
        const std::uint32_t first_sector = cluster_sector(cluster);
        if (first_sector == 0 ||
            !read_sector(first_sector + sector_index, sector_buffer)) return false;
        std::size_t amount = sector_size - in_sector;
        if (amount > info->size - position) amount = info->size - position;
        for (std::size_t i = 0; i < amount; ++i)
            sector_buffer[in_sector + i] = source[position + i];
        if (!nova::ata::write_sector(volume.device, first_sector + sector_index,
                                     sector_buffer)) return false;
        position += static_cast<std::uint32_t>(amount);
        if (position < info->size && position % cluster_bytes == 0) {
            cluster = next_cluster(cluster);
            if (cluster < 2 || cluster >= volume.cluster_count + 2) return false;
        }
    }
    return nova::ata::flush(volume.device);
}

}
