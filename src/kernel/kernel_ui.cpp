// ========================================
// Copyright Ioane Baidoshvili 2026.
// Distributed under the terms of the MIT License.
//
// Kernel UI util
// ========================================

#include <kernel_ui.hpp>
#include <graphics/draw_util.hpp>
#include <registry/output_registry.hpp>
#include <kernel_main.hpp>
#include <lib/string_util.hpp>
#include <lib/mem_util.hpp>

using namespace gui;

txt_section KernelGUI::active_gui_section = txt_section();
txt_section KernelGUI::default_gui_section = txt_section();
txt_section KernelGUI::notes_gui_section = txt_section();

void KernelGUI::set_active_gui_section(txt_section* sect) { active_gui_section = *sect; }
txt_section* KernelGUI::get_active_gui_section() { return &active_gui_section; }



void KernelGUI::initialize() {
    FramebufferDriver* fb = OutputRegistry::get_framebuffer();
    if(!fb) kprintf(PrintTypes::LOG_ERROR, "Couldn't get a framebuffer driver object to init kernel GUI\n");

    uint32_t screen_w = fb->get_screen_width();
    uint32_t screen_h = fb->get_screen_height();

    // A little beauty :)
    draw_line(FONT_WIDTH, FONT_HEIGHT, FONT_WIDTH, screen_h - FONT_HEIGHT, RGB_COLOR_WHITE);
    draw_line(screen_w - FONT_WIDTH, FONT_HEIGHT, screen_w - FONT_WIDTH, screen_h - FONT_HEIGHT, RGB_COLOR_WHITE);
    draw_line(FONT_WIDTH, FONT_HEIGHT, screen_w - FONT_WIDTH, FONT_HEIGHT, RGB_COLOR_WHITE);
    draw_line(FONT_WIDTH, screen_h - FONT_HEIGHT, screen_w - FONT_WIDTH, screen_h - FONT_HEIGHT, RGB_COLOR_WHITE);

    txt_section title_sect = txt_section(
        screen_w / 2 - (FONT_WIDTH * 8) / 2, 
        FONT_HEIGHT / 2, 
        screen_w / 2 + (FONT_WIDTH * 8) / 2, 
        FONT_WIDTH + FONT_WIDTH / 2, 
        FONT_WIDTH,
        FONT_HEIGHT
    );
    kputs(RGB_COLOR_WHITE, " MioOS ", title_sect);

    // Split bar for the bottom notes section
    uint32_t divider_y = screen_h - FONT_HEIGHT * 10;
    draw_line(FONT_WIDTH * 3, divider_y, screen_w - FONT_WIDTH * 3, divider_y, RGB_COLOR_LIGHT_GRAY);

    txt_section notes_title_sect = txt_section(
        screen_w / 2 - (FONT_WIDTH * 8) / 2,
        divider_y - FONT_HEIGHT / 2,
        screen_w / 2 + (FONT_WIDTH * 8) / 2,
        divider_y + FONT_HEIGHT / 2,
        FONT_WIDTH,
        FONT_HEIGHT
    );
    kputs(RGB_COLOR_LIGHT_GRAY, " Notes ", notes_title_sect);

    default_gui_section = txt_section(
        FONT_WIDTH * 2,
        FONT_HEIGHT * 2,
        screen_w - FONT_WIDTH * 2,
        divider_y - FONT_HEIGHT,
        FONT_WIDTH,
        FONT_HEIGHT
    );

    notes_gui_section = txt_section(
        FONT_WIDTH * 2,
        divider_y + FONT_HEIGHT,
        screen_w - FONT_WIDTH * 2,
        screen_h - FONT_HEIGHT * 2,
        FONT_WIDTH,
        FONT_HEIGHT
    );

    kputs(RGB_COLOR_LIGHT_GRAY, "Type command 'help' for list of commands\n\n", notes_gui_section);

#ifdef DEBUG_BUILD_WARNING
        kputs(RGB_COLOR_LIGHT_GRAY, "PS: All of the different subsystems log/print sensitive data about the machine \
(memory maps, addresses of vital hardware & software structures...). This is for development/debug purposes and is intentional! \
The sensitive data will be stripped away for a production/finished release if that day will come.\n", notes_gui_section);
#endif // DEBUG_BUILD_WARNING

    set_default_gui_section_as_active();

    fb->present();

    initialized = true;
}



void KernelGUI::kputchar(RGBAColor color, const char c, txt_section& sect) {
    if(c == '\n') {
        sect.curr_cords.col = 0;
        sect.curr_cords.row++;
    }
    // Backspace
    else if (c == '\b') {
        if (sect.curr_cords.col > 0) {
            sect.curr_cords.col--;
        } 
        else if (sect.curr_cords.row > 0) {
            sect.curr_cords.row--;
            sect.curr_cords.col = sect.max_cols - 1;
        } else {
            return; // At (0, 0), nothing to delete
        }

        uint32_t px = sect.startX + (sect.curr_cords.col * FONT_WIDTH);
        uint32_t py = sect.startY + (sect.curr_cords.row * FONT_HEIGHT);

        draw_char(px, py, ' ', color);
    }
    else {
        uint32_t px = sect.startX + (sect.curr_cords.col * FONT_WIDTH);
        uint32_t py = sect.startY + (sect.curr_cords.row * FONT_HEIGHT);
        
        draw_char(px, py, c, color);
        
        sect.curr_cords.col++;
        
        // Line wrap
        if (sect.curr_cords.col >= sect.max_cols) {
            sect.curr_cords.col = 0;
            sect.curr_cords.row++;
        }
    }

    if (sect.curr_cords.row >= sect.max_rows) {
        FramebufferDriver* fb = OutputRegistry::get_framebuffer();
        if (fb) {
            // Adjust these getters to match your FramebufferDriver methods
            uint8_t* fb_ptr = (uint8_t*)fb->get_buffer(); 
            uint32_t pitch = fb->get_pitch();
            uint32_t bpp = fb->get_bpp() / 8;
            
            uint32_t row_bytes = (sect.endX - sect.startX) * bpp;
            
            for (uint32_t y = sect.startY; y < sect.endY - FONT_HEIGHT; y++) {
                uint8_t* dest = fb_ptr + (y * pitch) + (sect.startX * bpp);
                uint8_t* src  = fb_ptr + ((y + FONT_HEIGHT) * pitch) + (sect.startX * bpp);
                
                memcpy(dest, src, row_bytes);
            }
            
            // Clear the bottom text row so new text isn't drawn over old text
            for (uint32_t y = sect.endY - FONT_HEIGHT; y < sect.endY; y++) {
                uint8_t* dest = fb_ptr + (y * pitch) + (sect.startX * bpp);
                memset(dest, 0, row_bytes);
            }

            fb->mark_dirty(sect.startY, sect.endY);
        }
        
        sect.curr_cords.row = sect.max_rows - 1;
    }
}

void KernelGUI::kputs(RGBAColor color, const char* str, txt_section& sect) {
    for (int i = 0; str[i] != '\0'; i++) {
        kputchar(color, str[i], sect);
    }
}


txt_coords kprintf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    txt_section* active_section = KernelGUI::get_active_gui_section();

    kvprintf(active_section, STD_PRINT, active_section->fg_color, fmt, args);
    va_end(args);
    return active_section->curr_cords;
}

txt_coords kprintf(const RGBAColor color, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    txt_section* active_section = KernelGUI::get_active_gui_section();

    kvprintf(active_section, STD_PRINT, color, fmt, args);
    va_end(args);
    return active_section->curr_cords;
}

txt_coords kprintf(const PrintTypes print_type, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    txt_section* active_section = KernelGUI::get_active_gui_section();

    kvprintf(active_section, print_type, active_section->fg_color, fmt, args);
    va_end(args);
    return active_section->curr_cords;
}

txt_coords kprintf(const PrintTypes print_type, const RGBAColor color, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    txt_section* active_section = KernelGUI::get_active_gui_section();

    kvprintf(active_section, print_type, color, fmt, args);
    va_end(args);
    return active_section->curr_cords;
}


// Core engine
void kvprintf(txt_section* sect, PrintTypes print_type, RGBAColor color, const char* fmt, va_list args) {
    if(!gui::KernelGUI::initialized) {
        char buf[1024];
        sprintf(buf, fmt, args);
        OutputRegistry::get_serial_logger()->write(buf);
        return;
    }

    // Print prefix based on print type
    switch (print_type) {
        case LOG_INFO:    gui::KernelGUI::kputs(RGB_COLOR_LIGHT_GRAY, "[INFO] ", *sect); break;
        case LOG_WARNING: gui::KernelGUI::kputs(RGB_COLOR_YELLOW, "[WARN] ", *sect); break;
        case LOG_ERROR:   gui::KernelGUI::kputs(RGB_COLOR_RED, "[FAIL] ", *sect); break;
        case STD_PRINT:   break;
    }

    // Parse format string
    for (int i = 0; fmt[i] != '\0'; i++) {
        if (fmt[i] == '%' && fmt[i+1] != '\0') {
            i++;
            char tmp_buf[65];
            
            switch (fmt[i]) {
                case 'd':
                case 'i': {
                    int64_t val = va_arg(args, int64_t);
                    itoa(val, tmp_buf, 10);
                    gui::KernelGUI::kputs(color, tmp_buf, *sect);
                    break;
                }
                case 'u': {
                    uint64_t val = va_arg(args, uint64_t);
                    utoa(val, tmp_buf, 10);
                    gui::KernelGUI::kputs(color, tmp_buf, *sect);
                    break;
                }
                case 'x':
                case 'X': {
                    uint64_t val = va_arg(args, uint64_t);
                    utoa(val, tmp_buf, 16);
                    gui::KernelGUI::kputs(color, tmp_buf, *sect);
                    break;
                }
                case 's': {
                    const char* s = va_arg(args, const char*);
                    if (!s) s = "(null)";
                    gui::KernelGUI::kputs(color, s, *sect);
                    break;
                }
                case 'c': {
                    char c = (char)va_arg(args, int);
                    gui::KernelGUI::kputchar(color, c, *sect);
                    break;
                }
                case '%': {
                    gui::KernelGUI::kputchar(color, '%', *sect);
                    break;
                }
                default: {
                    // Unknown specifier, print literally
                    gui::KernelGUI::kputchar(color, '%', *sect);
                    gui::KernelGUI::kputchar(color, fmt[i], *sect);
                    break;
                }
            }
        } else {
            // Standard character
            gui::KernelGUI::kputchar(color, fmt[i], *sect);
        }
    }

    // Show everything this call drew in one go
    OutputRegistry::get_framebuffer()->present();
}
