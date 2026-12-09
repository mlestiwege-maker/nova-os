
#include <cstdint>
#include <cstddef>
#include <limine.h>
#include "logger.hpp"
#include "interrupts.hpp"
#include "pmm.hpp"
#include "heap.hpp"
#include "scheduler.hpp"
#include "console.hpp"
#include "ramfs.hpp"
#include "ata.hpp"
#include "pci.hpp"
#include "syscall.hpp"
#include "usermode.hpp"
#include "vfs.hpp"
#include "ext2.hpp"
#include "network.hpp"
#include "graphics.hpp"
#include "window_manager.hpp"
#include "desktop.hpp"
#include "panic.hpp"
#include "compositor.hpp"
#include "input_manager.hpp"
#include "theme_engine.hpp"
#include "app_manager.hpp"

// ============================================================
// LIMINE BOOT PROTOCOL REQUESTS
// ============================================================

namespace {

__attribute__((used, section(".limine_requests")))
volatile std::uint64_t limine_base_revision[] =
    LIMINE_BASE_REVISION(6);

__attribute__((used, section(".limine_requests")))
volatile limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0,
    .response = nullptr
};

__attribute__((used, section(".limine_requests")))
volatile limine_memmap_request memory_map_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0,
    .response = nullptr
};

__attribute__((used, section(".limine_requests")))
volatile limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0,
    .response = nullptr
};

__attribute__((used, section(".limine_requests")))
volatile limine_rsdp_request rsdp_request = {
    .id = LIMINE_RSDP_REQUEST_ID,
    .revision = 0,
    .response = nullptr
};

__attribute__((used, section(".limine_requests_start")))
volatile std::uint64_t limine_requests_start_marker[] =
    LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests_end")))
volatile std::uint64_t limine_requests_end_marker[] =
    LIMINE_REQUESTS_END_MARKER;

void hcf();

}

// ============================================================
// C++ ABI SUPPORT
// ============================================================

extern "C" {
    int __cxa_atexit(void (*)(void *), void *, void *) {
        return 0;
    }

    void __cxa_pure_virtual() {
        hcf();
    }

    void __cxa_deleted_virtual() {
        hcf();
    }

    void *__dso_handle;

    int __cxa_guard_acquire(std::uint64_t *guard) {
        return *reinterpret_cast<std::uint8_t *>(guard) == 0;
    }

    void __cxa_guard_release(std::uint64_t *guard) {
        *reinterpret_cast<std::uint8_t *>(guard) = 1;
    }
}

extern void (*__init_array[])();
extern void (*__init_array_end[])();

// ============================================================
// FRAMEBUFFER, FONT AND DISPLAY HELPERS
// ============================================================

namespace {

void hcf() {
    for (;;) {
#if defined(__x86_64__)
        asm volatile("hlt");
#elif defined(__aarch64__) || defined(__riscv)
        asm volatile("wfi");
#elif defined(__loongarch64)
        asm volatile("idle 0");
#endif
    }
}

std::uint32_t fb_channel(
    std::uint8_t value,
    std::uint8_t mask_size,
    std::uint8_t mask_shift
) {
    if (mask_size == 0) {
        return 0;
    }

    const std::uint64_t max =
        (std::uint64_t{1} << mask_size) - 1;

    return static_cast<std::uint32_t>(
        ((static_cast<std::uint64_t>(value) * max / 255)
         << mask_shift)
    );
}

std::uint32_t fb_pixel(
    limine_framebuffer *fb,
    std::uint8_t red,
    std::uint8_t green,
    std::uint8_t blue
) {
    return fb_channel(red, fb->red_mask_size, fb->red_mask_shift)
         | fb_channel(green, fb->green_mask_size, fb->green_mask_shift)
         | fb_channel(blue, fb->blue_mask_size, fb->blue_mask_shift);
}

struct Glyph {
    char character;
    std::uint8_t rows[7];
};

// 5 x 7 bitmap font.
constexpr Glyph font[] = {
    {'A', {14,17,17,31,17,17,17}},
    {'B', {30,17,17,30,17,17,30}},
    {'C', {14,17,16,16,16,17,14}},
    {'D', {30,17,17,17,17,17,30}},
    {'E', {31,16,16,30,16,16,31}},
    {'F', {31,16,16,30,16,16,16}},
    {'G', {14,17,16,23,17,17,15}},
    {'H', {17,17,17,31,17,17,17}},
    {'I', {31,4,4,4,4,4,31}},
    {'J', {7,2,2,2,18,18,12}},
    {'K', {17,18,20,24,20,18,17}},
    {'L', {16,16,16,16,16,16,31}},
    {'M', {17,27,21,21,17,17,17}},
    {'N', {17,25,21,19,17,17,17}},
    {'O', {14,17,17,17,17,17,14}},
    {'P', {30,17,17,30,16,16,16}},
    {'Q', {14,17,17,17,21,18,13}},
    {'R', {30,17,17,30,20,18,17}},
    {'S', {15,16,16,14,1,1,30}},
    {'T', {31,4,4,4,4,4,4}},
    {'U', {17,17,17,17,17,17,14}},
    {'V', {17,17,17,17,17,10,4}},
    {'W', {17,17,17,21,21,21,10}},
    {'X', {17,17,10,4,10,17,17}},
    {'Y', {17,17,10,4,4,4,4}},
    {'Z', {31,1,2,4,8,16,31}},

    {'0', {14,17,19,21,25,17,14}},
    {'1', {4,12,4,4,4,4,14}},
    {'2', {14,17,1,2,4,8,31}},
    {'3', {30,1,1,14,1,1,30}},
    {'4', {2,6,10,18,31,2,2}},
    {'5', {31,16,16,30,1,1,30}},
    {'6', {14,16,16,30,17,17,14}},
    {'7', {31,1,2,4,8,8,8}},
    {'8', {14,17,17,14,17,17,14}},
    {'9', {14,17,17,15,1,1,14}},

    {'.', {0,0,0,0,0,12,12}},
    {':', {0,12,12,0,12,12,0}},
    {'-', {0,0,0,31,0,0,0}},
    {'/', {1,2,2,4,8,8,16}},
    {' ', {0,0,0,0,0,0,0}}
};

void fb_fill(limine_framebuffer *fb, std::uint32_t color) {
    auto *pixels =
        static_cast<volatile std::uint32_t *>(fb->address);

    const std::size_t stride = fb->pitch / 4;

    for (std::size_t y = 0; y < fb->height; ++y) {
        for (std::size_t x = 0; x < fb->width; ++x) {
            pixels[y * stride + x] = color;
        }
    }
}

void fb_rect(
    limine_framebuffer *fb,
    std::size_t x,
    std::size_t y,
    std::size_t width,
    std::size_t height,
    std::uint32_t color
) {
    if (x >= fb->width || y >= fb->height) {
        return;
    }

    if (width > fb->width - x) {
        width = fb->width - x;
    }

    if (height > fb->height - y) {
        height = fb->height - y;
    }

    auto *pixels =
        static_cast<volatile std::uint32_t *>(fb->address);

    const std::size_t stride = fb->pitch / 4;

    for (std::size_t row = 0; row < height; ++row) {
        for (std::size_t col = 0; col < width; ++col) {
            pixels[(y + row) * stride + x + col] = color;
        }
    }
}

void fb_char(
    limine_framebuffer *fb,
    std::size_t x,
    std::size_t y,
    char character,
    std::uint32_t color,
    std::size_t scale
) {
    const Glyph *glyph = nullptr;

    if (character >= 'a' && character <= 'z') {
        character = static_cast<char>(
            character - 'a' + 'A'
        );
    }

    for (const auto &candidate : font) {
        if (candidate.character == character) {
            glyph = &candidate;
            break;
        }
    }

    if (glyph == nullptr) {
        return;
    }

    for (std::size_t row = 0; row < 7; ++row) {
        for (std::size_t col = 0; col < 5; ++col) {
            if (glyph->rows[row] & (1u << (4 - col))) {
                fb_rect(
                    fb,
                    x + col * scale,
                    y + row * scale,
                    scale,
                    scale,
                    color
                );
            }
        }
    }
}

void fb_text(
    limine_framebuffer *fb,
    std::size_t x,
    std::size_t y,
    const char *text,
    std::uint32_t color,
    std::size_t scale
) {
    if (text == nullptr) {
        return;
    }

    while (*text != '\0') {
        fb_char(fb, x, y, *text, color, scale);
        x += 6 * scale;
        ++text;
    }
}

void fb_text_limit(limine_framebuffer *fb, std::size_t x, std::size_t y,
                   const char *text, std::uint32_t color,
                   std::size_t scale, std::size_t max_chars) {
    if (text == nullptr) return;
    for (std::size_t i = 0; i < max_chars && text[i] != '\0'; ++i)
        fb_char(fb, x + i * 6 * scale, y, text[i], color, scale);
}

void fb_append_decimal(char *text, std::size_t *position,
                       std::uint64_t value) {
    char digits[20];
    std::size_t count = 0;
    do {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0 && count < sizeof(digits));
    while (count != 0) text[(*position)++] = digits[--count];
    text[*position] = '\0';
}

void fb_triangle(limine_framebuffer *fb,
                 std::size_t ax, std::size_t ay,
                 std::size_t bx, std::size_t by,
                 std::size_t cx, std::size_t cy,
                 std::uint32_t color) {
    const std::size_t min_x = ax < bx ? (ax < cx ? ax : cx) : (bx < cx ? bx : cx);
    const std::size_t max_x = ax > bx ? (ax > cx ? ax : cx) : (bx > cx ? bx : cx);
    const std::size_t min_y = ay < by ? (ay < cy ? ay : cy) : (by < cy ? by : cy);
    const std::size_t max_y = ay > by ? (ay > cy ? ay : cy) : (by > cy ? by : cy);
    const std::int64_t area =
        (static_cast<std::int64_t>(bx) - ax) *
            (static_cast<std::int64_t>(cy) - ay) -
        (static_cast<std::int64_t>(by) - ay) *
            (static_cast<std::int64_t>(cx) - ax);
    if (area == 0) return;

    for (std::size_t y = min_y; y <= max_y && y < fb->height; ++y) {
        for (std::size_t x = min_x; x <= max_x && x < fb->width; ++x) {
            const std::int64_t ab =
                (static_cast<std::int64_t>(bx) - ax) *
                    (static_cast<std::int64_t>(y) - ay) -
                (static_cast<std::int64_t>(by) - ay) *
                    (static_cast<std::int64_t>(x) - ax);
            const std::int64_t bc =
                (static_cast<std::int64_t>(cx) - bx) *
                    (static_cast<std::int64_t>(y) - by) -
                (static_cast<std::int64_t>(cy) - by) *
                    (static_cast<std::int64_t>(x) - bx);
            const std::int64_t ca =
                (static_cast<std::int64_t>(ax) - cx) *
                    (static_cast<std::int64_t>(y) - cy) -
                (static_cast<std::int64_t>(ay) - cy) *
                    (static_cast<std::int64_t>(x) - cx);
            if ((area > 0 && ab >= 0 && bc >= 0 && ca >= 0) ||
                (area < 0 && ab <= 0 && bc <= 0 && ca <= 0)) {
                fb_rect(fb, x, y, 1, 1, color);
            }
        }
    }
}

std::size_t dock_left(const limine_framebuffer *fb) {
    constexpr std::size_t dock_width = 5 * 32 + 4 * 10 + 16;
    return fb->width > dock_width ? (fb->width - dock_width) / 2 : 0;
}

std::size_t desktop_console_top(const limine_framebuffer *fb) {
    return fb->height > 33 ? fb->height * 2 / 3 - 22 : fb->height / 2;
}

std::size_t dock_top(const limine_framebuffer *fb) {
    const std::size_t console_top = desktop_console_top(fb);
    return console_top > 46 ? console_top - 46 : 0;
}

void fb_desktop_background(limine_framebuffer *fb) {
    const std::size_t desktop_bottom = desktop_console_top(fb);
    auto *pixels = static_cast<volatile std::uint32_t *>(fb->address);
    const std::size_t stride = fb->pitch / 4;
    for (std::size_t y = 0; y < desktop_bottom; ++y) {
        const std::uint8_t red = static_cast<std::uint8_t>(2 + y * 2 / desktop_bottom);
        const std::uint8_t green = static_cast<std::uint8_t>(8 + y * 12 / desktop_bottom);
        const std::uint8_t blue = static_cast<std::uint8_t>(24 + y * 40 / desktop_bottom);
        const std::uint32_t color = fb_pixel(fb, red, green, blue);
        for (std::size_t x = 0; x < fb->width; ++x)
            pixels[y * stride + x] = color;
    }

    // Deterministic stars keep the wallpaper lightweight and reproducible.
    for (std::size_t i = 0; i < 120; ++i) {
        const std::size_t x = (i * 7919 + 137) % fb->width;
        const std::size_t y = (i * 3571 + 53) % (desktop_bottom * 2 / 3);
        const std::uint8_t brightness = static_cast<std::uint8_t>(120 + (i * 37) % 120);
        fb_rect(fb, x, y, 1, 1, fb_pixel(fb, brightness, brightness, 255));
    }

    const std::size_t base = desktop_bottom;
    fb_triangle(fb, fb->width * 38 / 100, base,
                fb->width * 61 / 100, base * 49 / 100,
                fb->width * 76 / 100, base,
                fb_pixel(fb, 12, 35, 72));
    fb_triangle(fb, fb->width * 53 / 100, base,
                fb->width * 71 / 100, base * 57 / 100,
                fb->width * 91 / 100, base,
                fb_pixel(fb, 8, 25, 57));
    fb_triangle(fb, fb->width * 57 / 100, base * 62 / 100,
                fb->width * 61 / 100, base * 49 / 100,
                fb->width * 65 / 100, base * 64 / 100,
                fb_pixel(fb, 105, 165, 220));
}

// ============================================================
// NOVA-OS STARTUP SCREEN
// ============================================================

void fb_nova_screen(limine_framebuffer *fb) {
    const auto background = fb_pixel(fb, 8, 12, 28);
    const auto white = fb_pixel(fb, 235, 242, 255);
    const auto blue = fb_pixel(fb, 65, 145, 255);
    const auto muted = fb_pixel(fb, 145, 165, 195);
    const auto green = fb_pixel(fb, 80, 220, 155);
    const auto panel = fb_pixel(fb, 15, 23, 43);
    const auto panel_edge = fb_pixel(fb, 35, 53, 83);

    fb_fill(fb, background);
    fb_desktop_background(fb);

    // Desktop header gives the framebuffer a persistent desktop frame while
    // kernel messages and the interactive shell use the lower console panel.
    fb_rect(fb, 0, 0, fb->width, 42, panel);
    fb_rect(fb, 0, 41, fb->width, 1, panel_edge);
    fb_rect(fb, 0, 0, 5, fb->height, blue);
    fb_text(fb, 20, 15, "NOVA OS", blue, 2);
    fb_text(fb, fb->width > 170 ? fb->width - 155 : 20, 18,
            "DESKTOP 0.1", muted, 1);

    const std::size_t left = fb->width / 10;
    const std::size_t top = fb->height / 8;

    fb_text(fb, left, top, "WELCOME TO NOVA", blue, 3);

    fb_text(
        fb, left, top + 40,
        "YOUR SYSTEM IS RUNNING",
        white, 1
    );

    fb_rect(
        fb, left, top + 64,
        fb->width * 3 / 5, 1, panel_edge
    );

    const std::size_t card_y = top + 83;
    const std::size_t available_width = fb->width > left + 24
        ? fb->width - left - 24 : 0;
    const std::size_t card_gap = 12;
    const std::size_t card_width = available_width > card_gap * 2
        ? (available_width - card_gap * 2) / 3 : available_width / 3;
    const std::size_t card_height = 62;
    const char *card_titles[4] = {"TERMINAL", "FILE MANAGER", "SYSTEM MONITOR", "SETTINGS"};
    const char *card_status[4] = {"OPEN COMMAND LINE", "BROWSE RAM FILES",
                                  "VIEW SYSTEM STATUS", "CONFIGURE NOVA"};
    for (std::size_t i = 0; i < 4; ++i) {
        const std::size_t card_x = left + i * (card_width + card_gap);
        fb_rect(fb, card_x, card_y, card_width, card_height, panel);
        fb_rect(fb, card_x, card_y, card_width, 1, panel_edge);
        fb_text(fb, card_x + 10, card_y + 10, card_titles[i], muted, 1);
        fb_text(fb, card_x + 10, card_y + 31, card_status[i], green, 1);
    }

    fb_text(
        fb, left, card_y + card_height + 20,
        "VERSION 0.1.0",
        muted, 1
    );
    fb_text(fb, left, card_y + card_height + 39,
            "CLICK A TILE OR PRESS TAB FOR APPS", blue, 1);

    // A compact launch dock anchors the shell. Its buttons are wired to
    // feedback actions while the corresponding applications are developed.
    const std::size_t dock_x = dock_left(fb);
    const std::size_t dock_y = dock_top(fb);
    constexpr std::size_t dock_width = 5 * 32 + 4 * 10 + 16;
    fb_rect(fb, dock_x, dock_y, dock_width, 48, panel);
    fb_rect(fb, dock_x, dock_y, dock_width, 1, panel_edge);
    static constexpr char dock_icons[5] = {'N', 'T', 'F', 'M', 'S'};
    const std::uint32_t dock_colors[5] = {blue, green, blue, green, muted};
    for (std::size_t i = 0; i < 5; ++i) {
        const std::size_t icon_x = dock_x + 8 + i * 42;
        const char icon_label[2] = {dock_icons[i], '\0'};
        fb_rect(fb, icon_x, dock_y + 8, 32, 32,
                fb_pixel(fb, 24, 43, 72));
        fb_text(fb, icon_x + 12, dock_y + 20, icon_label, dock_colors[i], 1);
    }

    const std::size_t console_top = desktop_console_top(fb);
    fb_rect(fb, 0, console_top, fb->width,
            fb->height - console_top, panel);
    fb_rect(fb, 0, console_top, fb->width, 1, panel_edge);
    fb_text(fb, left, console_top + 7, "SYSTEM CONSOLE", blue, 1);

    fb_text(
        fb, left, fb->height - 35,
        "NOVA OS  /  X86-64  /  LIMINE",
        muted, 1
    );
}

limine_framebuffer *log_framebuffer = nullptr;
std::size_t log_y = 0;

enum class WindowKind : std::uint8_t {
    NONE, TERMINAL, FILES, MONITOR, SETTINGS
};

struct DesktopWindow {
    WindowKind kind;
    std::size_t x;
    std::size_t y;
    std::size_t width;
    std::size_t height;
    std::size_t drag_x;
    std::size_t drag_y;
    std::size_t resize_start_x;
    std::size_t resize_start_y;
    std::size_t resize_start_width;
    std::size_t resize_start_height;
    std::size_t restore_x;
    std::size_t restore_y;
    std::size_t restore_width;
    std::size_t restore_height;
    bool visible;
    bool focused;
    std::size_t z_order;
    bool dragging;
    bool resizing;
    bool maximized;
};

DesktopWindow desktop_window{};
nova::ramfs::NodeId file_manager_directory = nova::ramfs::root_directory;
std::size_t file_manager_selection = 0;
std::size_t file_manager_list_offset = 0;
char file_manager_view[32]{};
bool file_manager_properties_mode = false;
bool file_manager_property_is_directory = false;
char file_manager_property_name[nova::ramfs::max_name_length + 1]{};
std::size_t file_manager_property_size = 0;
bool file_manager_search_editing = false;
char file_manager_search[nova::ramfs::max_name_length + 1]{};
bool file_manager_create_mode = false;
bool file_manager_create_folder = false;
bool file_manager_delete_confirm = false;
bool file_manager_save_as = false;
bool file_manager_rename_mode = false;
char file_manager_new_name[nova::ramfs::max_name_length + 1]{};
bool file_manager_edit_mode = false;
char file_manager_edit_buffer[nova::ramfs::max_file_size + 1]{};
std::size_t file_manager_edit_cursor = 0;
constexpr std::size_t window_buffer_width = 600;
constexpr std::size_t window_buffer_height = 360;
alignas(4) std::uint32_t window_background[
    window_buffer_width * window_buffer_height]{};
char recent_logs[8][96]{};
std::size_t recent_log_count = 0;
std::size_t recent_log_next = 0;
char terminal_input[80]{};
std::size_t terminal_cursor_position = 0;
char terminal_prompt[144] = "NOVA:/$";
bool launcher_visible = false;
constexpr std::size_t launcher_width = 244;
constexpr std::size_t launcher_height = 132;
std::size_t launcher_x = 12;
std::size_t launcher_y = 0;
alignas(4) std::uint32_t launcher_background[
    launcher_width * launcher_height]{};

char file_manager_lower(char character) {
    return character >= 'A' && character <= 'Z'
        ? static_cast<char>(character - 'A' + 'a') : character;
}

bool file_manager_name_matches(const char *name) {
    if (name == nullptr) return false;
    if (file_manager_search[0] == '\0') return true;
    for (std::size_t start = 0; name[start] != '\0'; ++start) {
        std::size_t i = 0;
        while (file_manager_search[i] != '\0' && name[start + i] != '\0' &&
               file_manager_lower(name[start + i]) ==
                   file_manager_lower(file_manager_search[i])) ++i;
        if (file_manager_search[i] == '\0') return true;
    }
    return false;
}

std::size_t file_manager_visible_count() {
    const std::size_t count = nova::ramfs::child_count(file_manager_directory);
    std::size_t visible = 0;
    for (std::size_t i = 0; i < count; ++i) {
        if (file_manager_name_matches(
                nova::ramfs::name_at(i, file_manager_directory))) ++visible;
    }
    return visible;
}

std::size_t file_manager_actual_index(std::size_t visible_index) {
    const std::size_t count = nova::ramfs::child_count(file_manager_directory);
    for (std::size_t i = 0; i < count; ++i) {
        if (!file_manager_name_matches(
                nova::ramfs::name_at(i, file_manager_directory))) continue;
        if (visible_index == 0) return i;
        --visible_index;
    }
    return static_cast<std::size_t>(-1);
}

void file_manager_keep_selection_visible(bool has_parent) {
    const std::size_t count = file_manager_visible_count();
    const std::size_t slots = has_parent ? 11 : 12;
    const std::size_t max_offset = count > slots ? count - slots : 0;
    if (file_manager_list_offset > max_offset)
        file_manager_list_offset = max_offset;
    if (has_parent && file_manager_selection == 0) {
        file_manager_list_offset = 0;
        return;
    }
    const std::size_t child_index =
        file_manager_selection - (has_parent ? 1 : 0);
    if (child_index < file_manager_list_offset)
        file_manager_list_offset = child_index;
    else if (child_index >= file_manager_list_offset + slots)
        file_manager_list_offset = child_index - slots + 1;
    if (file_manager_list_offset > max_offset)
        file_manager_list_offset = max_offset;
}

void capture_launcher_background() {
    if (log_framebuffer == nullptr) return;
    auto *pixels = static_cast<volatile std::uint32_t *>(
        log_framebuffer->address);
    const std::size_t stride = log_framebuffer->pitch / 4;
    for (std::size_t y = 0; y < launcher_height; ++y) {
        for (std::size_t x = 0; x < launcher_width; ++x) {
            launcher_background[y * launcher_width + x] =
                pixels[(launcher_y + y) * stride + launcher_x + x];
        }
    }
}

void close_launcher() {
    if (!launcher_visible || log_framebuffer == nullptr) return;
    auto *pixels = static_cast<volatile std::uint32_t *>(
        log_framebuffer->address);
    const std::size_t stride = log_framebuffer->pitch / 4;
    for (std::size_t y = 0; y < launcher_height; ++y) {
        for (std::size_t x = 0; x < launcher_width; ++x) {
            pixels[(launcher_y + y) * stride + launcher_x + x] =
                launcher_background[y * launcher_width + x];
        }
    }
    launcher_visible = false;
}

void open_launcher() {
    if (launcher_visible) {
        close_launcher();
        return;
    }
    if (log_framebuffer == nullptr ||
        log_framebuffer->width < launcher_width + 12 ||
        log_framebuffer->height < 40) return;
    const std::size_t desktop_bottom = desktop_console_top(log_framebuffer);
    if (desktop_bottom < launcher_height + 8) return;
    launcher_y = desktop_bottom - launcher_height - 8;
    capture_launcher_background();
    launcher_visible = true;
    const auto panel = fb_pixel(log_framebuffer, 8, 18, 40);
    const auto title = fb_pixel(log_framebuffer, 0, 200, 255);
    const auto border = fb_pixel(log_framebuffer, 0, 255, 200);
    const auto white = fb_pixel(log_framebuffer, 230, 250, 255);
    const auto muted = fb_pixel(log_framebuffer, 120, 220, 255);
    const auto blue = fb_pixel(log_framebuffer, 0, 220, 255);
    fb_rect(log_framebuffer, launcher_x, launcher_y,
            launcher_width, launcher_height, border);
    fb_rect(log_framebuffer, launcher_x + 1, launcher_y + 1,
            launcher_width - 2, launcher_height - 2, panel);
    fb_rect(log_framebuffer, launcher_x + 1, launcher_y + 1,
            launcher_width - 2, 25, title);
    fb_text(log_framebuffer, launcher_x + 10, launcher_y + 9,
            "APPS  TAB / 1-4", white, 1);
    static constexpr const char *items[4] = {
        "TERMINAL", "FILE MANAGER", "SYSTEM MONITOR", "SETTINGS"
    };
    for (std::size_t i = 0; i < 4; ++i) {
        const std::size_t item_y = launcher_y + 34 + i * 22;
        fb_rect(log_framebuffer, launcher_x + 8, item_y,
                launcher_width - 16, 20,
                i == 3 ? panel : fb_pixel(log_framebuffer, 18, 33, 57));
        fb_text(log_framebuffer, launcher_x + 18, item_y + 7,
                items[i], i == 3 ? muted : blue, 1);
    }
}

void capture_window_background() {
    if (log_framebuffer == nullptr || !desktop_window.visible) return;
    auto *pixels = static_cast<volatile std::uint32_t *>(
        log_framebuffer->address);
    const std::size_t stride = log_framebuffer->pitch / 4;
    for (std::size_t y = 0; y < desktop_window.height; ++y) {
        for (std::size_t x = 0; x < desktop_window.width; ++x) {
            window_background[y * window_buffer_width + x] =
                pixels[(desktop_window.y + y) * stride + desktop_window.x + x];
        }
    }
}

void restore_window_background() {
    if (log_framebuffer == nullptr || !desktop_window.visible) return;
    auto *pixels = static_cast<volatile std::uint32_t *>(
        log_framebuffer->address);
    const std::size_t stride = log_framebuffer->pitch / 4;
    for (std::size_t y = 0; y < desktop_window.height; ++y) {
        for (std::size_t x = 0; x < desktop_window.width; ++x) {
            pixels[(desktop_window.y + y) * stride + desktop_window.x + x] =
                window_background[y * window_buffer_width + x];
        }
    }
}

void draw_desktop_window() {
    if (log_framebuffer == nullptr || !desktop_window.visible) return;
    limine_framebuffer *fb = log_framebuffer;
    const auto panel = fb_pixel(fb, 10, 18, 34);
    const auto titlebar = fb_pixel(fb, 20, 38, 65);
    const auto border = fb_pixel(fb, 56, 112, 176);
    const auto white = fb_pixel(fb, 225, 238, 255);
    const auto muted = fb_pixel(fb, 145, 175, 210);
    const auto blue = fb_pixel(fb, 65, 165, 255);
    const auto green = fb_pixel(fb, 90, 225, 160);

    fb_rect(fb, desktop_window.x, desktop_window.y,
            desktop_window.width, desktop_window.height, border);
    fb_rect(fb, desktop_window.x + 1, desktop_window.y + 1,
            desktop_window.width - 2, desktop_window.height - 2, panel);
    fb_rect(fb, desktop_window.x + 1, desktop_window.y + 1,
            desktop_window.width - 2, 30, titlebar);
    const char *title = desktop_window.kind == WindowKind::TERMINAL
        ? "NOVA TERMINAL"
        : desktop_window.kind == WindowKind::FILES
            ? "FILE MANAGER - RAMFS ROOT"
            : desktop_window.kind == WindowKind::MONITOR
                ? "SYSTEM MONITOR" : "NOVA SETTINGS";
    fb_text_limit(fb, desktop_window.x + 12, desktop_window.y + 12,
                  title, white, 1, 42);
    fb_rect(fb, desktop_window.x + desktop_window.width - 77,
            desktop_window.y + 7, 18, 18,
            fb_pixel(fb, 31, 55, 87));
    if (desktop_window.maximized) {
        fb_rect(fb, desktop_window.x + desktop_window.width - 72,
                desktop_window.y + 12, 8, 8, white);
        fb_rect(fb, desktop_window.x + desktop_window.width - 70,
                desktop_window.y + 14, 8, 8, titlebar);
    } else {
        fb_rect(fb, desktop_window.x + desktop_window.width - 72,
                desktop_window.y + 12, 9, 8, white);
    }
    fb_rect(fb, desktop_window.x + desktop_window.width - 52,
            desktop_window.y + 7, 18, 18,
            fb_pixel(fb, 31, 55, 87));
    fb_text(fb, desktop_window.x + desktop_window.width - 46,
            desktop_window.y + 12, "_", white, 1);
    fb_rect(fb, desktop_window.x + desktop_window.width - 27,
            desktop_window.y + 7, 18, 18,
            fb_pixel(fb, 115, 42, 58));
    fb_text(fb, desktop_window.x + desktop_window.width - 21,
            desktop_window.y + 12, "X", white, 1);
    const auto grip = fb_pixel(fb, 105, 145, 195);
    for (std::size_t offset = 0; offset < 3; ++offset) {
        const std::size_t inset = 5 + offset * 3;
        fb_rect(fb, desktop_window.x + desktop_window.width - inset - 1,
                desktop_window.y + desktop_window.height - 3, 4, 1, grip);
        fb_rect(fb, desktop_window.x + desktop_window.width - 3,
                desktop_window.y + desktop_window.height - inset - 1, 1, 4,
                grip);
    }

    const std::size_t content_x = desktop_window.x + 14;
    std::size_t content_y = desktop_window.y + 46;
    const std::size_t line_limit = (desktop_window.width - 28) / 6;
    if (desktop_window.kind == WindowKind::TERMINAL) {
        const std::size_t lines = recent_log_count < 7 ? recent_log_count : 7;
        const std::size_t first =
            (recent_log_next + 8 - lines) % 8;
        for (std::size_t i = 0; i < lines; ++i) {
            fb_text_limit(fb, content_x, content_y,
                          recent_logs[(first + i) % 8], muted, 1,
                          line_limit);
            content_y += 15;
        }
        const std::size_t prompt_y = desktop_window.y + desktop_window.height - 30;
        std::size_t prompt_chars = 0;
        while (terminal_prompt[prompt_chars] != '\0' &&
               prompt_chars < line_limit) ++prompt_chars;
        fb_text_limit(fb, content_x, prompt_y, terminal_prompt,
                      green, 1, line_limit);
        std::size_t input_length = 0;
        while (terminal_input[input_length] != '\0') ++input_length;
        const std::size_t available_chars = line_limit > prompt_chars
            ? line_limit - prompt_chars : 0;
        const std::size_t visible_chars = available_chars;
        const std::size_t start = visible_chars != 0 &&
                                  terminal_cursor_position >= visible_chars
            ? terminal_cursor_position - visible_chars + 1 : 0;
        const std::size_t shown = input_length - start < visible_chars
            ? input_length - start : visible_chars;
        if (shown != 0)
            fb_text_limit(fb, content_x + prompt_chars * 6, prompt_y,
                          terminal_input + start, white, 1, shown);
        fb_rect(fb, content_x + prompt_chars * 6 +
                    6 * (terminal_cursor_position - start),
                prompt_y - 1, 1, 9, blue);
    } else if (desktop_window.kind == WindowKind::FILES) {
        char path[128];
        if (nova::ramfs::current_path(file_manager_directory, path, sizeof(path))) {
            fb_text_limit(fb, content_x, content_y, "PATH:", blue, 1, 6);
            fb_text_limit(fb, content_x + 36, content_y, path,
                          white, 1, line_limit > 6 ? line_limit - 6 : 0);
        }
        content_y += 20;
        fb_rect(fb, content_x, content_y, 94, 18,
                fb_pixel(fb, 24, 48, 79));
        fb_text(fb, content_x + 7, content_y + 6, "NEW FILE", blue, 1);
        fb_rect(fb, content_x + 102, content_y, 112, 18,
                fb_pixel(fb, 24, 48, 79));
        fb_text(fb, content_x + 109, content_y + 6,
                "NEW FOLDER", blue, 1);
        content_y += 25;
        if (file_manager_create_mode) {
            fb_text(fb, content_x, content_y, "NAME:", blue, 1);
            fb_text_limit(fb, content_x + 42, content_y,
                          file_manager_new_name, white, 1,
                          line_limit > 7 ? line_limit - 7 : 0);
            std::size_t name_length = 0;
            while (file_manager_new_name[name_length] != '\0') ++name_length;
            fb_rect(fb, content_x + 42 + name_length * 6,
                    content_y - 1, 1, 9, blue);
            content_y += 22;
            fb_text(fb, content_x, content_y,
                    file_manager_save_as
                        ? "TYPE A NEW NAME; ENTER SAVES A COPY"
                        : file_manager_rename_mode
                            ? "TYPE NEW NAME; ENTER RENAMES FILE"
                            : file_manager_create_folder
                                ? "TYPE FOLDER NAME; ENTER CREATES IT"
                                : "TYPE FILE NAME; ENTER CREATES IT",
                    muted, 1);
            content_y += 16;
            fb_text(fb, content_x, content_y,
                    "ESC CANCELS  /  USE LETTERS, NUMBERS, . _ -",
                    muted, 1);
        } else if (file_manager_properties_mode) {
            fb_rect(fb, content_x, content_y, 56, 18,
                    fb_pixel(fb, 24, 48, 79));
            fb_text(fb, content_x + 8, content_y + 6, "BACK", blue, 1);
            content_y += 26;
            fb_text(fb, content_x, content_y, "PROPERTIES", blue, 1);
            content_y += 20;
            fb_text(fb, content_x, content_y, "NAME:", muted, 1);
            fb_text_limit(fb, content_x + 42, content_y,
                          file_manager_property_name, white, 1,
                          line_limit > 7 ? line_limit - 7 : 0);
            content_y += 20;
            fb_text(fb, content_x, content_y, "TYPE:", muted, 1);
            fb_text(fb, content_x + 42, content_y,
                    file_manager_property_is_directory
                        ? "DIRECTORY" : "FILE",
                    white, 1);
            content_y += 20;
            fb_text(fb, content_x, content_y,
                    file_manager_property_is_directory
                        ? "CHILD ITEMS:" : "SIZE: BYTES",
                    muted, 1);
            char amount[24]{};
            std::size_t amount_pos = 0;
            fb_append_decimal(amount, &amount_pos,
                              file_manager_property_size);
            fb_text(fb, content_x + 84, content_y, amount, white, 1);
            content_y += 22;
            fb_text(fb, content_x, content_y,
                    "RAMFS CONTENTS ARE TEMPORARY UNTIL REBOOT",
                    muted, 1);
            content_y += 18;
            fb_text(fb, content_x, content_y, "B OR ESC RETURNS",
                    blue, 1);
        } else if (file_manager_view[0] != '\0' && file_manager_edit_mode) {
            fb_rect(fb, content_x, content_y, 86, 18,
                    fb_pixel(fb, 24, 48, 79));
            fb_text(fb, content_x + 8, content_y + 6, "SAVE AS", blue, 1);
            fb_text(fb, content_x + 96, content_y + 6,
                    "F2 SAVE AS / TAB SAVE / ESC CANCEL", muted, 1);
            content_y += 22;
            std::size_t row = 0;
            std::size_t size = 0;
            while (file_manager_edit_buffer[size] != '\0') ++size;
            if (file_manager_edit_cursor > size)
                file_manager_edit_cursor = size;
            std::size_t column = 0;
            for (std::size_t i = 0; i <= size && row < 10; ++i) {
                if (i == file_manager_edit_cursor) {
                    fb_rect(fb, content_x + column * 6,
                            content_y - 1, 1, 9, blue);
                }
                if (i == size) break;
                const char ch = file_manager_edit_buffer[i];
                if (ch == '\n' || column >= line_limit) {
                    content_y += 14;
                    ++row;
                    column = 0;
                    if (ch == '\n') continue;
                }
                if (ch >= 32 && ch <= 126) {
                    fb_char(fb, content_x + column * 6, content_y,
                            ch, white, 1);
                    ++column;
                }
            }
            fb_text(fb, content_x, content_y, "CHARS:", muted, 1);
            char count[4] = {
                static_cast<char>('0' + (size / 100) % 10),
                static_cast<char>('0' + (size / 10) % 10),
                static_cast<char>('0' + size % 10), '\0'
            };
            fb_text(fb, content_x + 42, content_y, count, muted, 1);
        } else if (file_manager_view[0] != '\0') {
            if (file_manager_delete_confirm) {
                fb_text(fb, content_x, content_y,
                        "DELETE? PRESS Y TO CONFIRM; ESC CANCELS.",
                        fb_pixel(fb, 255, 190, 70), 1);
                content_y += 20;
                fb_rect(fb, content_x, content_y, 86, 18,
                        fb_pixel(fb, 24, 48, 79));
                fb_text(fb, content_x + 8, content_y + 6, "CANCEL", blue, 1);
                fb_rect(fb, content_x + 94, content_y, 86, 18,
                        fb_pixel(fb, 92, 35, 48));
                fb_text(fb, content_x + 102, content_y + 6, "DELETE", white, 1);
                content_y += 25;
            } else {
                fb_rect(fb, content_x, content_y, 56, 18,
                        fb_pixel(fb, 24, 48, 79));
                fb_text(fb, content_x + 8, content_y + 6, "BACK", blue, 1);
                fb_rect(fb, content_x + 64, content_y, 56, 18,
                        fb_pixel(fb, 24, 48, 79));
                fb_text(fb, content_x + 72, content_y + 6, "EDIT", blue, 1);
                fb_rect(fb, content_x + 128, content_y, 72, 18,
                        fb_pixel(fb, 92, 35, 48));
                fb_text(fb, content_x + 136, content_y + 6, "DELETE", white, 1);
                fb_rect(fb, content_x + 208, content_y, 86, 18,
                        fb_pixel(fb, 24, 48, 79));
                fb_text(fb, content_x + 216, content_y + 6,
                        "RENAME", blue, 1);
            }
            content_y += 20;
            fb_text_limit(fb, content_x, content_y, file_manager_view,
                          white, 1, line_limit);
            content_y += 18;
            fb_text(fb, content_x, content_y,
                    "E EDIT / R RENAME / D DELETE / B BACK",
                    blue, 1);
            content_y += 16;
            const char *contents = nova::ramfs::read(
                file_manager_view, file_manager_directory);
            std::size_t row = 0;
            while (contents != nullptr && *contents != '\0' && row < 9) {
                char line[96];
                std::size_t length = 0;
                while (*contents != '\0' && *contents != '\n' &&
                       length + 1 < sizeof(line)) {
                    line[length++] = *contents++;
                }
                if (*contents == '\n') ++contents;
                line[length] = '\0';
                fb_text_limit(fb, content_x, content_y, line,
                              muted, 1, line_limit);
                content_y += 15;
                ++row;
            }
        } else {
            fb_text(fb, content_x, content_y, "SEARCH /:", blue, 1);
            fb_text_limit(fb, content_x + 60, content_y, file_manager_search,
                          white, 1, line_limit > 10 ? line_limit - 10 : 0);
            if (file_manager_search_editing) {
                std::size_t search_length = 0;
                while (file_manager_search[search_length] != '\0')
                    ++search_length;
                fb_rect(fb, content_x + 60 + search_length * 6,
                        content_y - 1, 1, 9, blue);
            } else if (file_manager_search[0] == '\0') {
                fb_text(fb, content_x + 120, content_y,
                        "PRESS / TO FILTER", muted, 1);
            }
            content_y += 20;
            const bool has_parent =
                file_manager_search[0] == '\0' &&
                file_manager_directory != nova::ramfs::root_directory;
            if (file_manager_directory != nova::ramfs::root_directory) {
                if (file_manager_selection == 0) {
                    fb_rect(fb, content_x - 4, content_y - 2,
                            desktop_window.width - 20, 15,
                            fb_pixel(fb, 24, 48, 79));
                }
                fb_text(fb, content_x, content_y, "[UP] ..", blue, 1);
                content_y += 16;
            }
            const std::size_t count = file_manager_visible_count();
            if (count == 0) {
                fb_text(fb, content_x, content_y,
                        file_manager_search[0] == '\0'
                            ? "FOLDER IS EMPTY" : "NO MATCHING ITEMS",
                        muted, 1);
            }
            const std::size_t slots = has_parent ? 11 : 12;
            const std::size_t max_offset = count > slots ? count - slots : 0;
            if (file_manager_list_offset > max_offset)
                file_manager_list_offset = max_offset;
            const std::size_t shown = count - file_manager_list_offset < slots
                ? count - file_manager_list_offset : slots;
            for (std::size_t i = 0; i < shown; ++i) {
                const std::size_t actual_index =
                    file_manager_actual_index(file_manager_list_offset + i);
                const char *name = actual_index ==
                        static_cast<std::size_t>(-1) ? nullptr
                    : nova::ramfs::name_at(actual_index,
                                           file_manager_directory);
                if (name == nullptr) continue;
                if (file_manager_selection == file_manager_list_offset + i +
                                                 (has_parent ? 1 : 0)) {
                    fb_rect(fb, content_x - 4, content_y - 2,
                            desktop_window.width - 20, 15,
                            fb_pixel(fb, 24, 48, 79));
                }
                fb_text(fb, content_x, content_y,
                        nova::ramfs::is_directory(name, file_manager_directory)
                            ? "[DIR]" : "[FILE]", blue, 1);
                fb_text_limit(fb, content_x + 42, content_y, name,
                              white, 1, line_limit > 7 ? line_limit - 7 : 0);
                content_y += 16;
            }
            if (count > shown) {
                char scroll_status[32] = "ITEMS ";
                std::size_t pos = 6;
                fb_append_decimal(scroll_status, &pos,
                                  file_manager_list_offset + 1);
                scroll_status[pos++] = '-';
                fb_append_decimal(scroll_status, &pos,
                                  file_manager_list_offset + shown);
                scroll_status[pos++] = '/';
                fb_append_decimal(scroll_status, &pos, count);
                scroll_status[pos] = '\0';
                fb_text(fb, content_x, content_y, scroll_status, muted, 1);
            }
        }
    } else if (desktop_window.kind == WindowKind::MONITOR) {
        fb_text(fb, content_x, content_y, "UPTIME SECONDS", muted, 1);
        char uptime[24]{};
        std::size_t uptime_pos = 0;
        fb_append_decimal(uptime, &uptime_pos, nova::timer_ticks() / 100);
        fb_text(fb, content_x + 120, content_y, uptime, white, 1);
        content_y += 22;
        fb_text(fb, content_x, content_y, "KERNEL TASKS", muted, 1);
        char task_count[24]{};
        std::size_t task_pos = 0;
        fb_append_decimal(task_count, &task_pos,
                          nova::scheduler::kernel_task_count());
        fb_text(fb, content_x + 120, content_y, task_count, white, 1);
        content_y += 22;
        const std::uint64_t total_pages = nova::pmm::total_page_count();
        const std::uint64_t free_pages = nova::pmm::free_page_count();
        const std::uint64_t used_pages = total_pages > free_pages
            ? total_pages - free_pages : 0;
        char memory[64] = "PMM ALLOCATED: ";
        std::size_t memory_pos = 15;
        fb_append_decimal(&memory[0], &memory_pos,
                          (used_pages * nova::pmm::page_size) / 1048576);
        const char separator[] = " MiB / ";
        for (std::size_t i = 0; separator[i] != '\0'; ++i)
            memory[memory_pos++] = separator[i];
        memory[memory_pos] = '\0';
        fb_append_decimal(memory, &memory_pos,
                          (total_pages * nova::pmm::page_size) / 1048576);
        const char mib[] = " MiB";
        for (std::size_t i = 0; mib[i] != '\0'; ++i)
            memory[memory_pos++] = mib[i];
        memory[memory_pos] = '\0';
        fb_text_limit(fb, content_x, content_y, memory, white, 1,
                      line_limit);
        content_y += 22;
        const std::size_t bar_width = desktop_window.width - 56;
        fb_rect(fb, content_x, content_y, bar_width, 9,
                fb_pixel(fb, 22, 38, 62));
        if (total_pages != 0) {
            const std::size_t used_width = static_cast<std::size_t>(
                (used_pages * bar_width) / total_pages);
            if (used_width != 0)
                fb_rect(fb, content_x, content_y, used_width, 9, blue);
        }
        content_y += 20;
        fb_text(fb, content_x, content_y, "ATA STORAGE", blue, 1);
        content_y += 18;
        bool disk_found = false;
        for (unsigned index = 0; index < 2; ++index) {
            nova::ata::DeviceInfo info{};
            if (!nova::ata::device_info(index, &info)) continue;
            disk_found = true;
            char disk_line[64] = "ATA";
            std::size_t disk_pos = 3;
            fb_append_decimal(disk_line, &disk_pos, index);
            const char prefix[] = ": ";
            disk_line[disk_pos++] = prefix[0];
            disk_line[disk_pos++] = prefix[1];
            for (std::size_t i = 0; info.model[i] != '\0' &&
                 disk_pos + 1 < sizeof(disk_line); ++i)
                disk_line[disk_pos++] = info.model[i];
            disk_line[disk_pos] = '\0';
            fb_text_limit(fb, content_x, content_y, disk_line, white, 1,
                          line_limit);
            content_y += 16;
        }
        if (!disk_found) {
            fb_text(fb, content_x, content_y, "NO ATA DISK DETECTED",
                    muted, 1);
            content_y += 16;
        }
        fb_text(fb, content_x, content_y,
                "CPU / NETWORK METRICS NOT AVAILABLE YET", muted, 1);
    } else {
        fb_text(fb, content_x, content_y, "DISPLAY", blue, 1);
        content_y += 22;
        char resolution[48] = "RESOLUTION: ";
        std::size_t position = 12;
        fb_append_decimal(resolution, &position, fb->width);
        resolution[position++] = ' ';
        resolution[position++] = 'x';
        resolution[position++] = ' ';
        fb_append_decimal(resolution, &position, fb->height);
        resolution[position] = '\0';
        fb_text_limit(fb, content_x, content_y, resolution, white, 1,
                      line_limit);
        content_y += 22;
        fb_text(fb, content_x, content_y, "COLOR DEPTH: 32 BPP", white, 1);
        content_y += 22;
        fb_text(fb, content_x, content_y, "APPEARANCE", blue, 1);
        content_y += 22;
        fb_text(fb, content_x, content_y, "THEME: NOVA DARK BLUE", white, 1);
        content_y += 22;
        fb_text(fb, content_x, content_y, "INPUT DEVICES", blue, 1);
        content_y += 22;
        fb_text(fb, content_x, content_y, "PS/2 MOUSE: ONLINE", white, 1);
        content_y += 22;
        fb_text(fb, content_x, content_y, "KEYBOARD: ONLINE", white, 1);
    }
}

void open_desktop_window(WindowKind kind) {
    if (log_framebuffer == nullptr) return;
    if (launcher_visible) close_launcher();
    if (desktop_window.visible) {
        restore_window_background();
    }
    desktop_window.kind = kind;
    if (kind == WindowKind::FILES) {
        file_manager_directory = nova::ramfs::root_directory;
        file_manager_selection = 0;
        file_manager_list_offset = 0;
        file_manager_search_editing = false;
        file_manager_search[0] = '\0';
        file_manager_view[0] = '\0';
        file_manager_properties_mode = false;
        file_manager_create_mode = false;
        file_manager_delete_confirm = false;
        file_manager_edit_mode = false;
        file_manager_save_as = false;
        file_manager_rename_mode = false;
        file_manager_new_name[0] = '\0';
    }
    desktop_window.width = log_framebuffer->width < window_buffer_width + 20
        ? log_framebuffer->width - 20 : 500;
    desktop_window.height = log_framebuffer->height < window_buffer_height + 100
        ? log_framebuffer->height - 100 : 300;
    desktop_window.x = (log_framebuffer->width - desktop_window.width) / 2;
    desktop_window.y = 58;
    desktop_window.dragging = false;
    desktop_window.resizing = false;
    desktop_window.maximized = false;
    desktop_window.visible = true;
    capture_window_background();
    draw_desktop_window();
}

void toggle_desktop_window_maximize() {
    if (log_framebuffer == nullptr || !desktop_window.visible) return;
    restore_window_background();
    if (desktop_window.maximized) {
        desktop_window.x = desktop_window.restore_x;
        desktop_window.y = desktop_window.restore_y;
        desktop_window.width = desktop_window.restore_width;
        desktop_window.height = desktop_window.restore_height;
        desktop_window.maximized = false;
    } else {
        desktop_window.restore_x = desktop_window.x;
        desktop_window.restore_y = desktop_window.y;
        desktop_window.restore_width = desktop_window.width;
        desktop_window.restore_height = desktop_window.height;
        std::size_t max_width = log_framebuffer->width > 20
            ? log_framebuffer->width - 20 : log_framebuffer->width;
        if (max_width > window_buffer_width) max_width = window_buffer_width;
        const std::size_t desktop_bottom =
            desktop_console_top(log_framebuffer);
        std::size_t max_height = desktop_bottom > 42
            ? desktop_bottom - 42 : 1;
        if (max_height > window_buffer_height)
            max_height = window_buffer_height;
        desktop_window.width = max_width;
        desktop_window.height = max_height;
        desktop_window.x = (log_framebuffer->width - max_width) / 2;
        desktop_window.y = 42;
        desktop_window.maximized = true;
    }
    capture_window_background();
    draw_desktop_window();
}

bool framebuffer_key_event(char key) {
    if (file_manager_search_editing && desktop_window.visible &&
        desktop_window.kind == WindowKind::FILES) {
        if (key == 27) {
            file_manager_search_editing = false;
            file_manager_search[0] = '\0';
            file_manager_selection = 0;
            file_manager_list_offset = 0;
        } else if (key == '\n') {
            file_manager_search_editing = false;
            file_manager_selection = 0;
            file_manager_list_offset = 0;
        } else if (key == '\b') {
            std::size_t length = 0;
            while (file_manager_search[length] != '\0') ++length;
            if (length != 0) file_manager_search[length - 1] = '\0';
            file_manager_selection = 0;
            file_manager_list_offset = 0;
        } else if ((key >= 'a' && key <= 'z') ||
                   (key >= 'A' && key <= 'Z') ||
                   (key >= '0' && key <= '9') || key == '.' ||
                   key == '_' || key == '-') {
            std::size_t length = 0;
            while (file_manager_search[length] != '\0') ++length;
            if (length < nova::ramfs::max_name_length) {
                file_manager_search[length] = key;
                file_manager_search[length + 1] = '\0';
                file_manager_selection = 0;
                file_manager_list_offset = 0;
            }
        }
        draw_desktop_window();
        return true;
    }
    if (file_manager_create_mode && desktop_window.visible &&
        desktop_window.kind == WindowKind::FILES) {
        if (key == 27) {
            file_manager_create_mode = false;
            file_manager_new_name[0] = '\0';
            if (file_manager_save_as) file_manager_edit_mode = true;
            file_manager_save_as = false;
            file_manager_rename_mode = false;
        } else if (key == '\b') {
            std::size_t length = 0;
            while (file_manager_new_name[length] != '\0') ++length;
            if (length != 0) file_manager_new_name[length - 1] = '\0';
        } else if (key == '\n') {
            bool created = false;
            const bool saving_copy = file_manager_save_as;
            const bool renaming = file_manager_rename_mode;
            if (file_manager_new_name[0] != '\0' && renaming) {
                created = nova::ramfs::rename(
                    file_manager_view, file_manager_new_name,
                    file_manager_directory);
                if (created) {
                    std::size_t i = 0;
                    while (file_manager_new_name[i] != '\0' &&
                           i + 1 < sizeof(file_manager_view)) {
                        file_manager_view[i] = file_manager_new_name[i];
                        ++i;
                    }
                    file_manager_view[i] = '\0';
                }
            } else if (file_manager_new_name[0] != '\0' && saving_copy) {
                bool exists = false;
                const std::size_t count = nova::ramfs::child_count(
                    file_manager_directory);
                for (std::size_t i = 0; i < count; ++i) {
                    const char *name = nova::ramfs::name_at(
                        i, file_manager_directory);
                    std::size_t j = 0;
                    while (name != nullptr && name[j] != '\0' &&
                           name[j] == file_manager_new_name[j]) ++j;
                    if (name != nullptr && name[j] == '\0' &&
                        file_manager_new_name[j] == '\0') exists = true;
                }
                if (!exists && nova::ramfs::create(
                                   file_manager_new_name,
                                   file_manager_directory) &&
                    nova::ramfs::write(file_manager_new_name,
                                       file_manager_edit_buffer,
                                       file_manager_directory)) {
                    std::size_t i = 0;
                    while (file_manager_new_name[i] != '\0' &&
                           i + 1 < sizeof(file_manager_view)) {
                        file_manager_view[i] = file_manager_new_name[i];
                        ++i;
                    }
                    file_manager_view[i] = '\0';
                    file_manager_edit_mode = false;
                    created = true;
                }
            } else if (file_manager_new_name[0] != '\0') {
                created = file_manager_create_folder
                    ? nova::ramfs::create_directory(
                          file_manager_new_name, file_manager_directory)
                    : nova::ramfs::create(
                          file_manager_new_name, file_manager_directory);
            }
            if (created) {
                file_manager_create_mode = false;
                if (!saving_copy && !renaming) file_manager_view[0] = '\0';
                nova::log(nova::LogLevel::INFO,
                          saving_copy
                              ? "File copy saved in RAM filesystem"
                              : renaming
                                  ? "File renamed"
                                  : file_manager_create_folder
                                      ? "Folder created in RAM filesystem"
                                      : "File created in RAM filesystem");
                file_manager_new_name[0] = '\0';
                file_manager_save_as = false;
                file_manager_rename_mode = false;
            } else {
                nova::log(nova::LogLevel::WARNING,
                          saving_copy
                              ? "Save As failed; name may exist or RAMFS is full"
                              : renaming
                                  ? "Rename failed; name may exist or be invalid"
                                  : "Could not create item; check name and RAMFS capacity");
            }
        } else if ((key >= 'a' && key <= 'z') ||
                   (key >= 'A' && key <= 'Z') ||
                   (key >= '0' && key <= '9') || key == '.' ||
                   key == '_' || key == '-') {
            std::size_t length = 0;
            while (file_manager_new_name[length] != '\0') ++length;
            if (length < nova::ramfs::max_name_length) {
                file_manager_new_name[length] = key;
                file_manager_new_name[length + 1] = '\0';
            }
        }
        if (desktop_window.visible) draw_desktop_window();
        return true;
    }
    if (file_manager_edit_mode && desktop_window.visible &&
        desktop_window.kind == WindowKind::FILES) {
        if (key == 27) {
            file_manager_edit_mode = false;
            file_manager_edit_cursor = 0;
            nova::log(nova::LogLevel::INFO, "File edits discarded");
        } else if (key == 8) {
            file_manager_create_mode = true;
            file_manager_create_folder = false;
            file_manager_save_as = true;
            file_manager_rename_mode = false;
            file_manager_edit_mode = false;
            file_manager_new_name[0] = '\0';
        } else if (key == '\t') {
            if (nova::ramfs::write(file_manager_view,
                                  file_manager_edit_buffer,
                                  file_manager_directory)) {
                file_manager_edit_mode = false;
                file_manager_edit_cursor = 0;
                nova::log(nova::LogLevel::INFO,
                          "File saved to RAM filesystem");
            } else {
                nova::log(nova::LogLevel::WARNING,
                          "File save failed; RAMFS limit is 255 characters");
            }
        } else if (key == '\b') {
            if (file_manager_edit_cursor != 0) {
                std::size_t i = file_manager_edit_cursor - 1;
                while (file_manager_edit_buffer[i] != '\0') {
                    file_manager_edit_buffer[i] =
                        file_manager_edit_buffer[i + 1];
                    ++i;
                }
                --file_manager_edit_cursor;
            }
        } else if (key == 7) {
            if (file_manager_edit_buffer[file_manager_edit_cursor] != '\0') {
                std::size_t i = file_manager_edit_cursor;
                while (file_manager_edit_buffer[i] != '\0') {
                    file_manager_edit_buffer[i] =
                        file_manager_edit_buffer[i + 1];
                    ++i;
                }
            }
        } else if (key == 1) {
            if (file_manager_edit_cursor != 0) --file_manager_edit_cursor;
        } else if (key == 2) {
            if (file_manager_edit_buffer[file_manager_edit_cursor] != '\0')
                ++file_manager_edit_cursor;
        } else if (key == 3) {
            while (file_manager_edit_cursor != 0 &&
                   file_manager_edit_buffer[file_manager_edit_cursor - 1] != '\n')
                --file_manager_edit_cursor;
        } else if (key == 4) {
            while (file_manager_edit_buffer[file_manager_edit_cursor] != '\0' &&
                   file_manager_edit_buffer[file_manager_edit_cursor] != '\n')
                ++file_manager_edit_cursor;
        } else if (key == 5 || key == 6) {
            std::size_t line_start = file_manager_edit_cursor;
            while (line_start != 0 &&
                   file_manager_edit_buffer[line_start - 1] != '\n')
                --line_start;
            const std::size_t column = file_manager_edit_cursor - line_start;
            if (key == 5 && line_start != 0) {
                const std::size_t previous_end = line_start - 1;
                std::size_t previous_start = previous_end;
                while (previous_start != 0 &&
                       file_manager_edit_buffer[previous_start - 1] != '\n')
                    --previous_start;
                const std::size_t previous_length =
                    previous_end - previous_start;
                file_manager_edit_cursor = previous_start +
                    (column < previous_length ? column : previous_length);
            } else if (key == 6) {
                std::size_t next_start = file_manager_edit_cursor;
                while (file_manager_edit_buffer[next_start] != '\0' &&
                       file_manager_edit_buffer[next_start] != '\n')
                    ++next_start;
                if (file_manager_edit_buffer[next_start] == '\n') {
                    ++next_start;
                    std::size_t next_end = next_start;
                    while (file_manager_edit_buffer[next_end] != '\0' &&
                           file_manager_edit_buffer[next_end] != '\n')
                        ++next_end;
                    const std::size_t next_length = next_end - next_start;
                    file_manager_edit_cursor = next_start +
                        (column < next_length ? column : next_length);
                }
            }
        } else if (key == '\n' || (key >= 32 && key <= 126)) {
            std::size_t length = 0;
            while (file_manager_edit_buffer[length] != '\0') ++length;
            if (length < nova::ramfs::max_file_size) {
                for (std::size_t i = length + 1; i > file_manager_edit_cursor; --i)
                    file_manager_edit_buffer[i] =
                        file_manager_edit_buffer[i - 1];
                file_manager_edit_buffer[file_manager_edit_cursor++] = key;
            }
        }
        if (desktop_window.visible) draw_desktop_window();
        return true;
    }
    if (file_manager_delete_confirm && desktop_window.visible &&
        desktop_window.kind == WindowKind::FILES) {
        if (key == 27 || key == 'n' || key == 'N') {
            file_manager_delete_confirm = false;
        } else if (key == 'y' || key == 'Y') {
            if (nova::ramfs::remove(file_manager_view,
                                   file_manager_directory)) {
                file_manager_view[0] = '\0';
                nova::log(nova::LogLevel::INFO,
                          "File deleted from RAM filesystem");
            } else {
                nova::log(nova::LogLevel::WARNING,
                          "Could not delete file from RAM filesystem");
            }
            file_manager_delete_confirm = false;
        }
        draw_desktop_window();
        return true;
    }
    if (file_manager_properties_mode && desktop_window.visible &&
        desktop_window.kind == WindowKind::FILES) {
        if (key == 27 || key == 'b' || key == 'B' || key == '\n') {
            file_manager_properties_mode = false;
        }
        draw_desktop_window();
        return true;
    }
    if (desktop_window.visible && desktop_window.kind == WindowKind::FILES &&
        file_manager_view[0] != '\0' && !file_manager_edit_mode &&
        !file_manager_create_mode) {
        if (key == 27 || key == 'b' || key == 'B') {
            file_manager_view[0] = '\0';
        } else if (key == 'p' || key == 'P') {
            std::size_t i = 0;
            while (file_manager_view[i] != '\0' &&
                   i + 1 < sizeof(file_manager_property_name)) {
                file_manager_property_name[i] = file_manager_view[i];
                ++i;
            }
            file_manager_property_name[i] = '\0';
            file_manager_property_is_directory = false;
            file_manager_property_size = 0;
            const char *contents = nova::ramfs::read(
                file_manager_view, file_manager_directory);
            while (contents != nullptr && contents[
                       file_manager_property_size] != '\0')
                ++file_manager_property_size;
            file_manager_properties_mode = true;
        } else if (key == 'e' || key == 'E') {
            const char *contents = nova::ramfs::read(
                file_manager_view, file_manager_directory);
            std::size_t i = 0;
            while (contents != nullptr && contents[i] != '\0' &&
                   i < nova::ramfs::max_file_size) {
                file_manager_edit_buffer[i] = contents[i];
                ++i;
            }
            file_manager_edit_buffer[i] = '\0';
            file_manager_edit_cursor = i;
            file_manager_edit_mode = true;
        } else if (key == 'r' || key == 'R') {
            file_manager_create_mode = true;
            file_manager_create_folder = false;
            file_manager_rename_mode = true;
            file_manager_save_as = false;
            file_manager_new_name[0] = '\0';
        } else if (key == 'd' || key == 'D') {
            file_manager_delete_confirm = true;
        } else {
            return false;
        }
        draw_desktop_window();
        return true;
    }
    if (desktop_window.visible && desktop_window.kind == WindowKind::FILES &&
        file_manager_view[0] == '\0' && !file_manager_create_mode &&
        !file_manager_properties_mode &&
        !file_manager_delete_confirm) {
        const bool has_parent =
            file_manager_directory != nova::ramfs::root_directory;
        const std::size_t matching_count = file_manager_visible_count();
        const std::size_t total_rows = matching_count + (has_parent ? 1 : 0);
        if (key == 27 && file_manager_search[0] != '\0') {
            file_manager_search[0] = '\0';
            file_manager_selection = 0;
            file_manager_list_offset = 0;
            draw_desktop_window();
            return true;
        }
        if (key == '/') {
            file_manager_search_editing = true;
            file_manager_search[0] = '\0';
            file_manager_selection = 0;
            file_manager_list_offset = 0;
            draw_desktop_window();
            return true;
        }
        if (key == 'p' || key == 'P') {
            if (total_rows != 0 &&
                !(has_parent && file_manager_selection == 0)) {
                const std::size_t visible_index =
                    file_manager_selection - (has_parent ? 1 : 0);
                const std::size_t child_index =
                    file_manager_actual_index(file_manager_list_offset +
                                              visible_index);
                const char *name = child_index ==
                        static_cast<std::size_t>(-1) ? nullptr
                    : nova::ramfs::name_at(child_index,
                                           file_manager_directory);
                if (name != nullptr) {
                    std::size_t i = 0;
                    while (name[i] != '\0' &&
                           i + 1 < sizeof(file_manager_property_name)) {
                        file_manager_property_name[i] = name[i];
                        ++i;
                    }
                    file_manager_property_name[i] = '\0';
                    file_manager_property_is_directory =
                        nova::ramfs::is_directory(name,
                                                  file_manager_directory);
                    file_manager_property_size = 0;
                    if (file_manager_property_is_directory) {
                        nova::ramfs::NodeId directory;
                        if (nova::ramfs::change_directory(
                                name, file_manager_directory, &directory))
                            file_manager_property_size =
                                nova::ramfs::child_count(directory);
                    } else {
                        const char *contents = nova::ramfs::read(
                            name, file_manager_directory);
                        while (contents != nullptr && contents[
                                   file_manager_property_size] != '\0')
                            ++file_manager_property_size;
                    }
                    file_manager_properties_mode = true;
                }
            }
            draw_desktop_window();
            return true;
        }
        if (key == 5 || key == 6) {
            if (total_rows != 0) {
                if (key == 5 && file_manager_selection != 0)
                    --file_manager_selection;
                if (key == 6 && file_manager_selection + 1 < total_rows)
                    ++file_manager_selection;
                file_manager_keep_selection_visible(has_parent);
            } else {
                file_manager_selection = 0;
                file_manager_list_offset = 0;
            }
            draw_desktop_window();
            return true;
        }
        if (key == '\b') {
            nova::ramfs::NodeId parent;
            if (nova::ramfs::parent_directory(file_manager_directory, &parent)) {
                file_manager_directory = parent;
                file_manager_selection = 0;
                file_manager_search[0] = '\0';
                file_manager_list_offset = 0;
            }
            draw_desktop_window();
            return true;
        }
        if (key == '\n' && total_rows != 0) {
            if (has_parent && file_manager_selection == 0) {
                nova::ramfs::NodeId parent;
                if (nova::ramfs::parent_directory(file_manager_directory,
                                                  &parent)) {
                    file_manager_directory = parent;
                    file_manager_selection = 0;
                    file_manager_search[0] = '\0';
                    file_manager_list_offset = 0;
                }
            } else {
                const std::size_t visible_index =
                    file_manager_selection - (has_parent ? 1 : 0);
                const std::size_t child_index =
                    file_manager_actual_index(file_manager_list_offset +
                                              visible_index);
                const char *name = child_index ==
                        static_cast<std::size_t>(-1) ? nullptr
                    : nova::ramfs::name_at(child_index,
                                           file_manager_directory);
                if (name != nullptr && nova::ramfs::is_directory(
                                           name, file_manager_directory)) {
                    nova::ramfs::NodeId child;
                    if (nova::ramfs::change_directory(
                            name, file_manager_directory, &child)) {
                        file_manager_directory = child;
                        file_manager_selection = 0;
                        file_manager_search[0] = '\0';
                        file_manager_list_offset = 0;
                    }
                } else if (name != nullptr) {
                    std::size_t i = 0;
                    while (name[i] != '\0' &&
                           i + 1 < sizeof(file_manager_view)) {
                        file_manager_view[i] = name[i];
                        ++i;
                    }
                    file_manager_view[i] = '\0';
                }
            }
            draw_desktop_window();
            return true;
        }
    }
    if (key == '\t') {
        if (launcher_visible) close_launcher();
        else open_launcher();
        return true;
    }
    if (key == 27) {
        if (launcher_visible) {
            close_launcher();
        } else if (desktop_window.visible) {
            restore_window_background();
            desktop_window.visible = false;
            desktop_window.dragging = false;
            desktop_window.resizing = false;
        } else {
            return false;
        }
        return true;
    }
    if (!launcher_visible || key < '1' || key > '4') return false;

    close_launcher();
    if (key == '1') {
        open_desktop_window(WindowKind::TERMINAL);
        nova::log(nova::LogLevel::INFO, "Terminal window opened");
    } else if (key == '2') {
        open_desktop_window(WindowKind::FILES);
        nova::log(nova::LogLevel::INFO, "RAM filesystem window opened");
    } else if (key == '3') {
        open_desktop_window(WindowKind::MONITOR);
        nova::log(nova::LogLevel::INFO, "System monitor window opened");
    } else {
        open_desktop_window(WindowKind::SETTINGS);
        nova::log(nova::LogLevel::INFO, "Settings window opened");
    }
    return true;
}

void remember_log(const char *message) {
    std::size_t i = 0;
    while (message[i] != '\0' && i + 1 < sizeof(recent_logs[0])) {
        recent_logs[recent_log_next][i] = message[i];
        ++i;
    }
    recent_logs[recent_log_next][i] = '\0';
    recent_log_next = (recent_log_next + 1) % 8;
    if (recent_log_count < 8) ++recent_log_count;
}

// ============================================================
// FRAMEBUFFER LOGGER SINK
// ============================================================

void framebuffer_log(
    nova::LogLevel level,
    const char *message
) {
    if (log_framebuffer == nullptr || message == nullptr) {
        return;
    }

    const char *prefix = "INFO:";
    std::uint32_t color =
        fb_pixel(log_framebuffer, 80, 220, 155);

    switch (level) {
        case nova::LogLevel::INFO:
            prefix = "INFO:";
            break;

        case nova::LogLevel::WARNING:
            prefix = "WARN:";
            color = fb_pixel(log_framebuffer, 255, 190, 70);
            break;

        case nova::LogLevel::ERROR:
            prefix = "ERROR:";
            color = fb_pixel(log_framebuffer, 255, 90, 90);
            break;
    }

    const std::size_t log_top = desktop_console_top(log_framebuffer) + 22;
    const std::size_t log_bottom = log_framebuffer->height - 48;
    if (log_y + 18 > log_bottom) {
        auto *pixels = static_cast<volatile std::uint32_t *>(
            log_framebuffer->address);
        const std::size_t stride = log_framebuffer->pitch / 4;
        for (std::size_t y = log_top; y + 18 < log_bottom; ++y) {
            for (std::size_t x = 0; x < log_framebuffer->width; ++x) {
                pixels[y * stride + x] = pixels[(y + 18) * stride + x];
            }
        }
        fb_rect(log_framebuffer, 0, log_bottom - 18,
                log_framebuffer->width, 18,
                fb_pixel(log_framebuffer, 8, 12, 28));
        log_y = log_bottom - 18;
    }

    const std::size_t left = log_framebuffer->width / 10;

    fb_text(
        log_framebuffer,
        left,
        log_y,
        prefix,
        color,
        1
    );

    fb_text(
        log_framebuffer,
        left + 42,
        log_y,
        message,
        color,
        1
    );

    log_y += 18;
    remember_log(message);
    if (desktop_window.visible) draw_desktop_window();
}

void framebuffer_console_input(const char *line, std::size_t cursor) {
    if (log_framebuffer == nullptr) return;
    terminal_cursor_position = cursor;
    std::size_t input_length = 0;
    if (line != nullptr) {
        while (line[input_length] != '\0' && input_length + 1 < sizeof(terminal_input)) {
            terminal_input[input_length] = line[input_length];
            ++input_length;
        }
    }
    terminal_input[input_length] = '\0';
    const std::size_t y = log_framebuffer->height - 34;
    const std::size_t left = log_framebuffer->width / 10;
    const auto panel = fb_pixel(log_framebuffer, 15, 23, 43);
    const auto edge = fb_pixel(log_framebuffer, 35, 53, 83);
    const auto text = fb_pixel(log_framebuffer, 235, 242, 255);
    fb_rect(log_framebuffer, 0, y - 4, log_framebuffer->width, 30, panel);
    fb_rect(log_framebuffer, 0, y - 4, log_framebuffer->width, 1, edge);
    const std::size_t available_prompt_chars = log_framebuffer->width > left
        ? (log_framebuffer->width - left) / 6 : 0;
    std::size_t prompt_chars = 0;
    while (terminal_prompt[prompt_chars] != '\0' &&
           prompt_chars < available_prompt_chars) ++prompt_chars;
    fb_text_limit(log_framebuffer, left, y + 4, terminal_prompt,
                  fb_pixel(log_framebuffer, 65, 145, 255), 1,
                  available_prompt_chars);
    std::size_t length = 0;
    if (line != nullptr) while (line[length] != '\0') ++length;
    const std::size_t input_x = left + prompt_chars * 6 + 6;
    const std::size_t line_chars = log_framebuffer->width > input_x
        ? (log_framebuffer->width - input_x) / 6 : 0;
    const std::size_t start = line_chars != 0 && cursor >= line_chars
        ? cursor - line_chars + 1 : 0;
    const std::size_t shown = length - start < line_chars
        ? length - start : line_chars;
    if (line != nullptr && shown != 0)
        fb_text_limit(log_framebuffer, input_x, y + 4, line + start,
                      text, 1, shown);
    const std::size_t cursor_x = input_x + (cursor - start) * 6;
    fb_rect(log_framebuffer, cursor_x, y + 3, 1, 9, text);
    if (desktop_window.visible && desktop_window.kind == WindowKind::TERMINAL)
        draw_desktop_window();
}

void framebuffer_console_prompt(const char *path) {
    if (path == nullptr) return;
    const char prefix[] = "NOVA:";
    std::size_t position = 0;
    for (std::size_t i = 0; prefix[i] != '\0'; ++i)
        terminal_prompt[position++] = prefix[i];
    for (std::size_t i = 0; path[i] != '\0' &&
         position + 2 < sizeof(terminal_prompt); ++i)
        terminal_prompt[position++] = path[i];
    terminal_prompt[position++] = '$';
    terminal_prompt[position] = '\0';
    framebuffer_console_input(terminal_input, terminal_cursor_position);
}

void framebuffer_refresh() {
    if (log_framebuffer == nullptr) return;
    const std::size_t x = log_framebuffer->width > 170
        ? log_framebuffer->width - 155 : 8;
    const auto panel = fb_pixel(log_framebuffer, 15, 23, 43);
    const auto muted = fb_pixel(log_framebuffer, 120, 220, 255);
    fb_rect(log_framebuffer, x - 4, 5, log_framebuffer->width - x,
            32, panel);
    char uptime[32] = "UPTIME ";
    std::size_t position = 7;
    fb_append_decimal(uptime, &position, nova::timer_ticks() / 100);
    uptime[position++] = 'S';
    uptime[position] = '\0';
    fb_text(log_framebuffer, x, 18, uptime, muted, 1);
    if (desktop_window.visible && desktop_window.kind == WindowKind::MONITOR)
        draw_desktop_window();
}

void framebuffer_clear_console() {
    if (log_framebuffer == nullptr) return;
    const std::size_t top = desktop_console_top(log_framebuffer) + 22;
    const std::size_t bottom = log_framebuffer->height > 48
        ? log_framebuffer->height - 48 : log_framebuffer->height;
    if (bottom > top) {
        fb_rect(log_framebuffer, 0, top, log_framebuffer->width,
                bottom - top, fb_pixel(log_framebuffer, 8, 12, 28));
    }
    log_y = top;
    recent_log_count = 0;
    recent_log_next = 0;
    for (std::size_t i = 0; i < 8; ++i) recent_logs[i][0] = '\0';
    if (desktop_window.visible) draw_desktop_window();
}

std::size_t mouse_x = 0;
std::size_t mouse_y = 0;
std::uint8_t mouse_buttons = 0;
bool mouse_cursor_visible = false;

void toggle_mouse_cursor() {
    if (log_framebuffer == nullptr) return;
    static constexpr std::uint8_t shape[12] = {
        0x80, 0xC0, 0xA0, 0x90, 0x88, 0x84,
        0x82, 0x84, 0x8A, 0x92, 0x14, 0x14
    };
    auto *pixels = static_cast<volatile std::uint32_t *>(
        log_framebuffer->address);
    const std::size_t stride = log_framebuffer->pitch / 4;
    const std::uint32_t mask = fb_pixel(log_framebuffer, 255, 255, 255);
    for (std::size_t row = 0; row < 12; ++row) {
        for (std::size_t col = 0; col < 8; ++col) {
            if ((shape[row] & (0x80U >> col)) == 0) continue;
            const std::size_t x = mouse_x + col;
            const std::size_t y = mouse_y + row;
            if (x < log_framebuffer->width && y < log_framebuffer->height) {
                pixels[y * stride + x] ^= mask;
            }
        }
    }
}

void framebuffer_mouse_event(std::int16_t dx, std::int16_t dy,
                             std::uint8_t buttons) {
    if (log_framebuffer == nullptr) return;
    if (mouse_cursor_visible) toggle_mouse_cursor();
    mouse_cursor_visible = false;

    const auto clamp_axis = [](std::size_t current, std::int16_t delta,
                               std::size_t limit) {
        if (limit == 0) return std::size_t{0};
        const std::int64_t moved = static_cast<std::int64_t>(current) + delta;
        if (moved < 0) return std::size_t{0};
        if (static_cast<std::uint64_t>(moved) >= limit) return limit - 1;
        return static_cast<std::size_t>(moved);
    };
    mouse_x = clamp_axis(mouse_x, dx, log_framebuffer->width);
    mouse_y = clamp_axis(mouse_y, dy, log_framebuffer->height);
    const bool left_pressed = (buttons & 1) != 0 && (mouse_buttons & 1) == 0;
    const bool left_held = (buttons & 1) != 0;
    mouse_buttons = buttons;
    const auto show_cursor = [] {
        toggle_mouse_cursor();
        mouse_cursor_visible = true;
    };

    if (desktop_window.visible &&
        (desktop_window.dragging || desktop_window.resizing)) {
        if (!left_held) {
            desktop_window.dragging = false;
            desktop_window.resizing = false;
        } else {
            restore_window_background();
            if (desktop_window.resizing) {
                const std::size_t max_width =
                    log_framebuffer->width - desktop_window.x < window_buffer_width
                        ? log_framebuffer->width - desktop_window.x
                        : window_buffer_width;
                const std::size_t desktop_bottom =
                    desktop_console_top(log_framebuffer);
                const std::size_t available_height =
                    desktop_bottom > desktop_window.y
                        ? desktop_bottom - desktop_window.y : 1;
                const std::size_t max_height = available_height < window_buffer_height
                    ? available_height : window_buffer_height;
                std::int64_t wanted_width =
                    static_cast<std::int64_t>(desktop_window.resize_start_width) +
                    static_cast<std::int64_t>(mouse_x) -
                    static_cast<std::int64_t>(desktop_window.resize_start_x);
                std::int64_t wanted_height =
                    static_cast<std::int64_t>(desktop_window.resize_start_height) +
                    static_cast<std::int64_t>(mouse_y) -
                    static_cast<std::int64_t>(desktop_window.resize_start_y);
                const std::size_t min_width = max_width < 240 ? max_width : 240;
                const std::size_t min_height = max_height < 180 ? max_height : 180;
                if (wanted_width < static_cast<std::int64_t>(min_width))
                    wanted_width = static_cast<std::int64_t>(min_width);
                if (wanted_width > static_cast<std::int64_t>(max_width))
                    wanted_width = static_cast<std::int64_t>(max_width);
                if (wanted_height < static_cast<std::int64_t>(min_height))
                    wanted_height = static_cast<std::int64_t>(min_height);
                if (wanted_height > static_cast<std::int64_t>(max_height))
                    wanted_height = static_cast<std::int64_t>(max_height);
                desktop_window.width = static_cast<std::size_t>(wanted_width);
                desktop_window.height = static_cast<std::size_t>(wanted_height);
            } else {
                const std::size_t max_x =
                    log_framebuffer->width - desktop_window.width;
                const std::size_t desktop_bottom =
                    desktop_console_top(log_framebuffer);
                const std::size_t max_y = desktop_bottom > desktop_window.height
                    ? desktop_bottom - desktop_window.height : 42;
                desktop_window.x = mouse_x > desktop_window.drag_x
                    ? mouse_x - desktop_window.drag_x : 0;
                desktop_window.y = mouse_y > desktop_window.drag_y
                    ? mouse_y - desktop_window.drag_y : 0;
                if (desktop_window.x > max_x) desktop_window.x = max_x;
                if (desktop_window.y < 42) desktop_window.y = 42;
                if (desktop_window.y > max_y) desktop_window.y = max_y;
            }
            capture_window_background();
            draw_desktop_window();
            show_cursor();
            return;
        }
    }

    if (desktop_window.visible && left_pressed &&
        mouse_x >= desktop_window.x &&
        mouse_x < desktop_window.x + desktop_window.width &&
        mouse_y >= desktop_window.y &&
        mouse_y < desktop_window.y + desktop_window.height) {
        desktop_window.focused = true;
        const std::size_t close_left =
            desktop_window.x + desktop_window.width - 30;
        if (mouse_y < desktop_window.y + 31 && mouse_x >= close_left) {
            restore_window_background();
            desktop_window.visible = false;
            desktop_window.dragging = false;
            desktop_window.resizing = false;
            show_cursor();
            return;
        }
        const std::size_t minimize_left =
            desktop_window.x + desktop_window.width - 55;
        if (mouse_y < desktop_window.y + 31 &&
            mouse_x >= minimize_left && mouse_x < close_left) {
            restore_window_background();
            desktop_window.visible = false;
            desktop_window.dragging = false;
            desktop_window.resizing = false;
            show_cursor();
            return;
        }
        const std::size_t maximize_left =
            desktop_window.x + desktop_window.width - 80;
        if (mouse_y < desktop_window.y + 31 &&
            mouse_x >= maximize_left && mouse_x < minimize_left) {
            toggle_desktop_window_maximize();
            show_cursor();
            return;
        }
        if (mouse_x >= desktop_window.x + desktop_window.width - 16 &&
            mouse_y >= desktop_window.y + desktop_window.height - 16) {
            desktop_window.resizing = true;
            desktop_window.resize_start_x = mouse_x;
            desktop_window.resize_start_y = mouse_y;
            desktop_window.resize_start_width = desktop_window.width;
            desktop_window.resize_start_height = desktop_window.height;
        } else if (mouse_y < desktop_window.y + 31) {
            desktop_window.dragging = true;
            desktop_window.drag_x = mouse_x - desktop_window.x;
            desktop_window.drag_y = mouse_y - desktop_window.y;
        } else if (desktop_window.kind == WindowKind::FILES &&
                   mouse_y >= desktop_window.y + 66 &&
                   !file_manager_create_mode &&
                   !file_manager_search_editing) {
            if (mouse_y < desktop_window.y + 88) {
                const std::size_t content_x = desktop_window.x + 14;
                if (mouse_x >= content_x && mouse_x < content_x + 94) {
                    file_manager_create_folder = false;
                    file_manager_create_mode = true;
                    file_manager_new_name[0] = '\0';
                } else if (mouse_x >= content_x + 102 &&
                           mouse_x < content_x + 214) {
                    file_manager_create_folder = true;
                    file_manager_create_mode = true;
                    file_manager_new_name[0] = '\0';
                }
            } else if (file_manager_properties_mode) {
                if (mouse_y >= desktop_window.y + 91 &&
                    mouse_y < desktop_window.y + 109 &&
                    mouse_x >= desktop_window.x + 14 &&
                    mouse_x < desktop_window.x + 70) {
                    file_manager_properties_mode = false;
                }
            } else if (file_manager_view[0] != '\0') {
                if (file_manager_edit_mode &&
                    mouse_y >= desktop_window.y + 113 &&
                    mouse_x >= desktop_window.x + 14) {
                    std::size_t target_row =
                        (mouse_y - desktop_window.y - 113) / 14;
                    if (target_row > 9) target_row = 9;
                    const std::size_t target_column =
                        (mouse_x - desktop_window.x - 14) / 6;
                    const std::size_t line_limit =
                        (desktop_window.width - 28) / 6;
                    std::size_t size = 0;
                    while (file_manager_edit_buffer[size] != '\0') ++size;
                    std::size_t index = 0;
                    std::size_t row = 0;
                    std::size_t column = 0;
                    while (index < size && row < target_row) {
                        const char ch = file_manager_edit_buffer[index];
                        if (ch == '\n' || column >= line_limit) {
                            if (ch == '\n') ++index;
                            ++row;
                            column = 0;
                        } else {
                            ++index;
                            ++column;
                        }
                    }
                    while (index < size && column < target_column &&
                           column < line_limit &&
                           file_manager_edit_buffer[index] != '\n') {
                        ++index;
                        ++column;
                    }
                    file_manager_edit_cursor = index;
                } else if (file_manager_edit_mode &&
                           mouse_y >= desktop_window.y + 91 &&
                           mouse_y < desktop_window.y + 109 &&
                           mouse_x >= desktop_window.x + 14 &&
                           mouse_x < desktop_window.x + 100) {
                    file_manager_create_mode = true;
                    file_manager_create_folder = false;
                    file_manager_save_as = true;
                    file_manager_edit_mode = false;
                    file_manager_new_name[0] = '\0';
                } else if (file_manager_delete_confirm) {
                    if (mouse_y >= desktop_window.y + 111 &&
                        mouse_y < desktop_window.y + 131) {
                        const std::size_t content_x = desktop_window.x + 14;
                        if (mouse_x >= content_x &&
                            mouse_x < content_x + 86) {
                            file_manager_delete_confirm = false;
                        } else if (mouse_x >= content_x + 94 &&
                                   mouse_x < content_x + 180 &&
                                   nova::ramfs::remove(
                                       file_manager_view,
                                       file_manager_directory)) {
                            file_manager_view[0] = '\0';
                            file_manager_delete_confirm = false;
                            nova::log(nova::LogLevel::INFO,
                                      "File deleted from RAM filesystem");
                        } else if (mouse_x >= content_x + 94 &&
                                   mouse_x < content_x + 180) {
                            file_manager_delete_confirm = false;
                            nova::log(nova::LogLevel::WARNING,
                                      "Could not delete file from RAM filesystem");
                        }
                    }
                } else if (mouse_y >= desktop_window.y + 91 &&
                           mouse_y < desktop_window.y + 111) {
                    const std::size_t content_x = desktop_window.x + 14;
                    if (mouse_x >= content_x && mouse_x < content_x + 56) {
                        file_manager_view[0] = '\0';
                    } else if (mouse_x >= content_x + 64 &&
                               mouse_x < content_x + 120) {
                        const char *contents = nova::ramfs::read(
                            file_manager_view, file_manager_directory);
                        std::size_t i = 0;
                        while (contents != nullptr && contents[i] != '\0' &&
                               i < nova::ramfs::max_file_size) {
                            file_manager_edit_buffer[i] = contents[i];
                            ++i;
                        }
                        file_manager_edit_buffer[i] = '\0';
                        file_manager_edit_cursor = i;
                        file_manager_edit_mode = true;
                    } else if (mouse_x >= content_x + 128 &&
                               mouse_x < content_x + 200) {
                        file_manager_delete_confirm = true;
                    } else if (mouse_x >= content_x + 208 &&
                               mouse_x < content_x + 294) {
                        file_manager_create_mode = true;
                        file_manager_create_folder = false;
                        file_manager_rename_mode = true;
                        file_manager_new_name[0] = '\0';
                    }
                }
            } else if (mouse_y >= desktop_window.y + 111) {
                const std::size_t row =
                    (mouse_y - desktop_window.y - 111) / 16;
                const bool has_parent =
                    file_manager_search[0] == '\0' &&
                    file_manager_directory != nova::ramfs::root_directory;
                if (has_parent && row == 0) {
                    nova::ramfs::NodeId parent;
                    if (nova::ramfs::parent_directory(file_manager_directory,
                                                     &parent)) {
                        file_manager_directory = parent;
                        file_manager_selection = 0;
                        file_manager_search[0] = '\0';
                        file_manager_list_offset = 0;
                    }
                } else if (row < 12 &&
                           row >= (has_parent ? 1 : 0)) {
                    const std::size_t visible_index =
                        row - (has_parent ? 1 : 0);
                    const std::size_t slots = has_parent ? 11 : 12;
                    const std::size_t count = file_manager_visible_count();
                    const std::size_t shown = count - file_manager_list_offset < slots
                        ? count - file_manager_list_offset : slots;
                    if (visible_index >= shown) {
                        draw_desktop_window();
                        return;
                    }
                    const std::size_t child_index =
                        file_manager_actual_index(file_manager_list_offset +
                                                  visible_index);
                    const char *name = child_index ==
                            static_cast<std::size_t>(-1) ? nullptr
                        : nova::ramfs::name_at(child_index,
                                               file_manager_directory);
                    if (name != nullptr) {
                        if (nova::ramfs::is_directory(name,
                                                      file_manager_directory)) {
                            nova::ramfs::NodeId child;
                            if (nova::ramfs::change_directory(
                                    name, file_manager_directory, &child)) {
                                file_manager_directory = child;
                                file_manager_selection = 0;
                                file_manager_search[0] = '\0';
                                file_manager_list_offset = 0;
                            }
                        } else {
                            std::size_t i = 0;
                            while (name[i] != '\0' &&
                                   i + 1 < sizeof(file_manager_view)) {
                                file_manager_view[i] = name[i];
                                ++i;
                            }
                            file_manager_view[i] = '\0';
                            file_manager_delete_confirm = false;
                            file_manager_edit_mode = false;
                        }
                    }
                }
                draw_desktop_window();
            }
            draw_desktop_window();
        }
        show_cursor();
        return;
    }

    if (desktop_window.visible && left_held && desktop_window.dragging) {
        show_cursor();
        return;
    }

    if (!left_pressed) {
        show_cursor();
        return;
    }

    if (launcher_visible) {
        const bool inside_launcher =
            mouse_x >= launcher_x && mouse_x < launcher_x + launcher_width &&
            mouse_y >= launcher_y && mouse_y < launcher_y + launcher_height;
        if (inside_launcher) {
            const std::size_t row = mouse_y >= launcher_y + 34
                ? (mouse_y - launcher_y - 34) / 22 : 4;
            close_launcher();
            if (row == 0) {
                open_desktop_window(WindowKind::TERMINAL);
                nova::log(nova::LogLevel::INFO, "Terminal window opened");
            } else if (row == 1) {
                open_desktop_window(WindowKind::FILES);
                nova::log(nova::LogLevel::INFO, "RAM filesystem window opened");
            } else if (row == 2) {
                open_desktop_window(WindowKind::MONITOR);
                nova::log(nova::LogLevel::INFO, "System monitor window opened");
            } else if (row == 3) {
                open_desktop_window(WindowKind::SETTINGS);
                nova::log(nova::LogLevel::INFO, "Settings window opened");
            }
            show_cursor();
            return;
        }
        close_launcher();
    }

    const std::size_t launch_x = dock_left(log_framebuffer);
    const std::size_t launch_y = dock_top(log_framebuffer);
    constexpr std::size_t launch_width = 5 * 32 + 4 * 10 + 16;
    if (mouse_y >= launch_y && mouse_y < launch_y + 48 &&
        mouse_x >= launch_x + 8 && mouse_x < launch_x + launch_width - 8) {
        const std::size_t item = (mouse_x - launch_x - 8) / 42;
        if (item == 1) {
            open_desktop_window(WindowKind::TERMINAL);
            nova::log(nova::LogLevel::INFO, "Terminal window opened");
        } else if (item == 2) {
            open_desktop_window(WindowKind::FILES);
            nova::log(nova::LogLevel::INFO, "RAM filesystem window opened");
        } else if (item == 3) {
            open_desktop_window(WindowKind::MONITOR);
            nova::log(nova::LogLevel::INFO, "System monitor window opened");
        } else if (item == 4) {
            open_desktop_window(WindowKind::SETTINGS);
            nova::log(nova::LogLevel::INFO, "Settings window opened");
        } else if (item == 0) {
            open_launcher();
        }
        show_cursor();
        return;
    }

    const std::size_t left = log_framebuffer->width / 10;
    const std::size_t top = log_framebuffer->height / 8;
    const std::size_t gap = 12;
    const std::size_t available = log_framebuffer->width > left + 24
        ? log_framebuffer->width - left - 24 : 0;
    const std::size_t card_width = available > gap * 2
        ? (available - gap * 2) / 3 : available / 3;
    const std::size_t card_y = top + 83;
    if (mouse_y < card_y || mouse_y >= card_y + 62) {
        show_cursor();
        return;
    }
    for (std::size_t i = 0; i < 3; ++i) {
        const std::size_t card_x = left + i * (card_width + gap);
        if (mouse_x < card_x || mouse_x >= card_x + card_width) continue;
        static constexpr WindowKind apps[4] = {
            WindowKind::TERMINAL, WindowKind::FILES, WindowKind::MONITOR,
            WindowKind::SETTINGS
        };
        static constexpr const char *messages[4] = {
            "Terminal window opened",
            "RAM filesystem window opened",
            "System monitor window opened",
            "Settings window opened"
        };
        open_desktop_window(apps[i]);
        nova::log(nova::LogLevel::INFO, messages[i]);
        show_cursor();
        return;
    }
    show_cursor();
}

bool memory_allocator_self_check() {
    const std::uint64_t free_before = nova::pmm::free_page_count();
    const std::uint64_t physical = nova::pmm::allocate_zeroed_page();
    if (physical == 0) {
        return false;
    }

    auto *page = static_cast<volatile std::uint8_t *>(
        nova::pmm::physical_to_virtual(physical));
    if (page == nullptr) {
        nova::pmm::free_page(physical);
        return false;
    }
    for (std::size_t i = 0; i < nova::pmm::page_size; ++i) {
        if (page[i] != 0) {
            nova::pmm::free_page(physical);
            return false;
        }
    }
    page[0] = 0xA5;
    page[nova::pmm::page_size - 1] = 0x5A;
    if (page[0] != 0xA5 || page[nova::pmm::page_size - 1] != 0x5A ||
        !nova::pmm::free_page(physical) ||
        nova::pmm::free_page_count() != free_before) {
        return false;
    }

    auto *first = static_cast<std::uint8_t *>(nova::heap::allocate(128));
    auto *second = static_cast<std::uint8_t *>(nova::heap::allocate(512));
    auto *third = static_cast<std::uint8_t *>(nova::heap::allocate(64));
    if (first == nullptr || second == nullptr || third == nullptr) {
        if (first != nullptr) nova::heap::deallocate(first);
        if (second != nullptr) nova::heap::deallocate(second);
        if (third != nullptr) nova::heap::deallocate(third);
        return false;
    }

    first[0] = 0x11;
    second[511] = 0x22;
    third[0] = 0x33;
    const bool aligned =
        (reinterpret_cast<std::uintptr_t>(first) & 15) == 0 &&
        (reinterpret_cast<std::uintptr_t>(second) & 15) == 0 &&
        (reinterpret_cast<std::uintptr_t>(third) & 15) == 0;
    const bool first_freed = nova::heap::deallocate(first);
    const bool second_freed = nova::heap::deallocate(second);
    auto *coalesced = static_cast<std::uint8_t *>(nova::heap::allocate(600));
    const bool coalescing_worked = coalesced != nullptr;
    if (coalesced != nullptr) {
        nova::heap::deallocate(coalesced);
    }
    const bool third_freed = nova::heap::deallocate(third);

    return aligned && first_freed && second_freed && coalescing_worked &&
           third_freed && nova::pmm::free_page_count() == free_before;
}

void scheduler_task_a() {
    nova::log(nova::LogLevel::INFO, "Kernel task A running");
    std::uint64_t last = 0;
    for (;;) {
        const std::uint64_t now = nova::timer_ticks();
        if (now - last >= 100) {
            last = now;
            nova::log(nova::LogLevel::INFO, "Kernel task A tick");
        }
        asm volatile("hlt");
    }
}

void scheduler_task_b() {
    nova::log(nova::LogLevel::INFO, "Kernel task B running");
    std::uint64_t last = 0;
    for (;;) {
        const std::uint64_t now = nova::timer_ticks();
        if (now - last >= 100) {
            last = now;
            nova::log(nova::LogLevel::INFO, "Kernel task B tick");
        }
        asm volatile("hlt");
    }
}

void console_task() {
    nova::console::task();
}

} // namespace

// ============================================================
// KERNEL ENTRY POINT
// ============================================================

extern "C" void kmain() {
    // Check boot protocol support.
    if (!LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision)) {
        hcf();
    }

    // Run global C++ constructors.
    for (
        std::size_t i = 0;
        &__init_array[i] != __init_array_end;
        ++i
    ) {
        __init_array[i]();
    }

    // Draw a visible cyberpunk accent bar.
    if (framebuffer_request.response != nullptr &&
        framebuffer_request.response->framebuffer_count > 0) {
        limine_framebuffer *fb0 = framebuffer_request.response->framebuffers[0];
        for (std::size_t y = 0; y < 20 && y < fb0->height; ++y) {
            for (std::size_t x = 0; x < fb0->width; ++x) {
                auto *pixels = static_cast<volatile std::uint32_t *>(fb0->address);
                pixels[y * (fb0->pitch / 4) + x] = 0x0000FFFF;
            }
        }
    }

    // Verify that the bootloader supplied a framebuffer.
    if (framebuffer_request.response == nullptr ||
        framebuffer_request.response->framebuffer_count < 1) {
        hcf();
    }

    // Initialize every available supported framebuffer.
    for (
        std::uint64_t i = 0;
        i < framebuffer_request.response->framebuffer_count;
        ++i
    ) {
        limine_framebuffer *framebuffer =
            framebuffer_request.response->framebuffers[i];

        if (framebuffer == nullptr ||
            framebuffer->address == nullptr ||
            framebuffer->memory_model != LIMINE_FRAMEBUFFER_RGB ||
            framebuffer->bpp != 32 ||
            framebuffer->pitch < framebuffer->width * 4) {
            hcf();
        }

        fb_nova_screen(framebuffer);
        nova::graphics::set_framebuffer(framebuffer);

        // Attach the logger to this framebuffer.
        log_framebuffer = framebuffer;
        log_y = desktop_console_top(framebuffer) + 22;
        // Start the pointer in a useful visible area instead of the upper-left
        // corner, which otherwise makes the first dock interaction awkward.
        mouse_x = framebuffer->width / 2;
        mouse_y = framebuffer->height / 2;

        nova::set_log_sink(framebuffer_log);
        nova::console::set_input_sink(framebuffer_console_input);
        nova::console::set_prompt_sink(framebuffer_console_prompt);
        nova::console::set_key_sink(framebuffer_key_event);
        nova::console::set_mouse_sink(framebuffer_mouse_event);
        nova::console::set_refresh_sink(framebuffer_refresh);
        nova::console::set_clear_sink(framebuffer_clear_console);

        nova::log(
            nova::LogLevel::INFO,
            "Kernel initialized"
        );

        nova::log(
            nova::LogLevel::INFO,
            "Framebuffer active"
        );

        nova::log(
            nova::LogLevel::INFO,
            "Logger online"
        );
    }

    if (memory_map_request.response == nullptr || hhdm_request.response == nullptr ||
        !nova::pmm::initialize(memory_map_request.response,
                               hhdm_request.response->offset)) {
        nova::log(nova::LogLevel::ERROR, "Physical memory allocator failed");
        hcf();
    }
    nova::log(nova::LogLevel::INFO, "Physical memory and HHDM online");

    if (!nova::heap::initialize()) {
        nova::log(nova::LogLevel::ERROR, "Kernel heap initialization failed");
        hcf();
    }
    nova::log(nova::LogLevel::INFO, "Kernel heap online");

    if (!memory_allocator_self_check()) {
        nova::log(nova::LogLevel::ERROR, "Memory allocator check failed");
        hcf();
    }
    nova::log(nova::LogLevel::INFO, "Memory allocator check passed");

    if (!nova::ramfs::initialize()) {
        nova::log(nova::LogLevel::ERROR, "RAM filesystem initialization failed");
        hcf();
    }
    nova::log(nova::LogLevel::INFO, "RAM filesystem online");

    nova::ata::initialize();
    nova::log(nova::LogLevel::INFO, "ATA PIO discovery complete");

    // Initialize CPU exception handling after the framebuffer logger is ready.
    nova::initialize_interrupts();
    nova::pci::initialize();
    nova::syscall::initialize();
    nova::usermode::initialize();
    nova::vfs::initialize();
    nova::ext2::initialize();
    nova::network::initialize();
    nova::graphics::initialize();
    nova::window_manager::initialize();
    nova::desktop::initialize();
    nova::compositor::initialize();
    nova::input_manager::initialize();
    nova::theme_engine::initialize();
    nova::app_manager::initialize();
    if (rsdp_request.response == nullptr || rsdp_request.response->address == nullptr) {
        nova::log(nova::LogLevel::ERROR, "ACPI RSDP unavailable");
        hcf();
    }
    if (!nova::scheduler::initialize() ||
        !nova::scheduler::create_kernel_task(scheduler_task_a) ||
        !nova::scheduler::create_kernel_task(scheduler_task_b) ||
        !nova::scheduler::create_kernel_task(console_task)) {
        nova::log(nova::LogLevel::ERROR, "Kernel task setup failed");
        hcf();
    }
    nova::initialize_timer(rsdp_request.response->address);
    nova::scheduler::start();


    // The scheduler owns the CPU after it starts.
    hcf();
}
