// ========================================
// Copyright Ioane Baidoshvili 2026.
// Distributed under the terms of the MIT License.
//
// Graphics framebuffer driver
// ========================================

#include <drivers/framebuffer.hpp>
#include <mm/mm_defs.hpp>
#include <kernel_ui.hpp>
#include <kernel_panic.hpp>
#include <mm/paging.hpp>
#include <lib/mem_util.hpp>
#include <mm/pmm.hpp>

bool FramebufferDriver::initialize() {
    if(!fb_tag) {
        kernel_panic("Framebuffer tag not found!\n");
        return false;
    }
    if(fb_tag->framebuffer_type != MULTIBOOT_FRAMEBUFFER_TYPE_RGB) {
        kernel_panic("Invalid framebuffer type!\n");
        return false;
    }

    // Use pitch to calculate actual memory footprint
    screen_width = fb_tag->framebuffer_width;
    screen_height = fb_tag->framebuffer_height;
    screen_pitch = fb_tag->framebuffer_pitch;
    screen_bpp = fb_tag->framebuffer_bpp;
    fb_size = screen_pitch * screen_height; 

    uint64_t phys_addr = fb_tag->framebuffer_addr;
    uint64_t virt_addr = phys_addr + mem::HHDM_BASE;
    framebuffer = (uint32_t*)virt_addr;

    // Align starting addresses down to nearest page
    uint64_t map_phys = align_down(phys_addr, mem::PAGE_SIZE);
    uint64_t map_virt = align_down(virt_addr, mem::PAGE_SIZE);
    
    // Calculate how many pages we need to cover the fb_size
    uint64_t bytes_to_map = fb_size + (phys_addr - map_phys); 
    uint64_t pages = (bytes_to_map + mem::PAGE_SIZE - 1) / mem::PAGE_SIZE; 

    for (uint64_t i = 0; i < pages; i++) {
        mem::PagingError err = mem::PagingBackend::map_page(
            map_virt + (i * mem::PAGE_SIZE), 
            map_phys + (i * mem::PAGE_SIZE), 
            mem::PageFlags::Read | mem::PageFlags::Write | mem::PageFlags::WriteCombining
        );
        if (err != mem::PagingError::Success && i == 0) {
            kprintf(gui::PrintTypes::LOG_WARNING, "Couldn't map framebuffer as write-combining (paging error %u)\n", static_cast<uint64_t>(err));
        }
    }

    // Runs before the buddy allocator is up, so this comes from the bump allocator,
    // which isn't limited to BUDDY_MAX_ORDER sized blocks
    uint64_t back_pages = (fb_size + mem::PAGE_SIZE - 1) / mem::PAGE_SIZE;
    uint64_t back_phys = reinterpret_cast<uint64_t>(mem::PMM::alloc_pages(back_pages));
    back_buffer = reinterpret_cast<uint8_t*>(back_phys + mem::HHDM_BASE);
    memset(back_buffer, 0, fb_size);
    mark_dirty(0, screen_height);

    initialized = true;
    kprintf(gui::PrintTypes::LOG_INFO, "Initialized a framebuffer driver\n");
    return true;
}

void FramebufferDriver::put_pixel(const uint32_t x, const uint32_t y, const uint32_t color) {
    if (!back_buffer) return;
    if (x >= screen_width || y >= screen_height) return;

    mark_dirty(y, y + 1);
    uint8_t* pixel = back_buffer + y * screen_pitch + x * (screen_bpp / 8);

    switch (screen_bpp) {
        // RGBA
        case 32:
            pixel[0] = (color >> 0) & 0xFF;   // Blue
            pixel[1] = (color >> 8) & 0xFF;   // Green  
            pixel[2] = (color >> 16) & 0xFF;  // Red
            pixel[3] = (color >> 24) & 0xFF;  // Alpha (or 0xFF for opaque)
            break;
        // RGB
        case 24:
            pixel[0] = (color >> 0) & 0xFF;   // Blue
            pixel[1] = (color >> 8) & 0xFF;   // Green
            pixel[2] = (color >> 16) & 0xFF;  // Red
            break;
        default:
            return;
    }
}
    
uint32_t FramebufferDriver::get_pixel(const uint32_t x, const uint32_t y) {
    if (!back_buffer) return 0;
    if (x >= screen_width || y >= screen_height) return 0;

    // Calculate the byte address
    uint8_t* pixel_addr = back_buffer + y * screen_pitch + x * (screen_bpp / 8);

    if (screen_bpp == 32) {
        uint32_t color = *(uint32_t*)pixel_addr;

        // Mask out alpha
        return color & 0x00FFFFFF; 
    }
    
    return *(uint32_t*)pixel_addr;
}

void FramebufferDriver::mark_dirty(uint32_t top, uint32_t bottom) {
    if (bottom > screen_height) bottom = screen_height;
    if (top >= bottom) return;

    if (top < dirty_top) dirty_top = top;
    if (bottom > dirty_bottom) dirty_bottom = bottom;
}

void FramebufferDriver::present() {
    if (!back_buffer || dirty_top >= dirty_bottom) return;

    size_t offset = static_cast<size_t>(dirty_top) * screen_pitch;
    size_t bytes = static_cast<size_t>(dirty_bottom - dirty_top) * screen_pitch;
    memcpy(reinterpret_cast<uint8_t*>(framebuffer) + offset, back_buffer + offset, bytes);

    dirty_top = UINT32_MAX;
    dirty_bottom = 0;
}
