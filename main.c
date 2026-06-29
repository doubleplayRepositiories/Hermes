#include "hermes.h"

struct hermes_fb g_fb;

static void HERMES_NORETURN
hermes_panic(void)
{
    hermes_halt_forever();
}

bool
hermes_parse_multiboot2(uint64_t mb2_info_phys, struct hermes_fb *fb)
{
    uint8_t  *base    = (uint8_t *)(uintptr_t)mb2_info_phys;
    uint32_t  total_size;
    uint8_t  *end_ptr;
    uint8_t  *tag_ptr;

    if ((mb2_info_phys & 7ULL) != 0ULL) {
        return false;
    }

    hermes_memcpy(&total_size, base, sizeof(uint32_t));

    if (total_size < 8U) {
        return false;
    }

    end_ptr = base + total_size;
    tag_ptr = base + 8;

    fb->physical_address = 0;
    fb->width            = 0;
    fb->height           = 0;
    fb->pitch            = 0;
    fb->bpp              = 0;

    while (tag_ptr < end_ptr) {
        struct mb2_tag *tag;
        uint32_t tag_type;
        uint32_t tag_size;
        uint8_t *next_tag;

        if ((tag_ptr + 8) > end_ptr) {
            break;
        }

        tag = (struct mb2_tag *)(uintptr_t)tag_ptr;

        hermes_memcpy(&tag_type, &tag->type, sizeof(uint32_t));
        hermes_memcpy(&tag_size, &tag->size, sizeof(uint32_t));

        if (tag_size == 0U) {
            break;
        }

        if (tag_type == MB2_TAG_TYPE_END) {
            break;
        }

        if (tag_type == MB2_TAG_TYPE_FRAMEBUFFER) {
            if (tag_size >= sizeof(struct mb2_tag_framebuffer)) {
                struct mb2_tag_framebuffer *fb_tag =
                    (struct mb2_tag_framebuffer *)(uintptr_t)tag_ptr;

                uint64_t fb_addr;
                uint32_t fb_pitch, fb_width, fb_height;
                uint8_t  fb_bpp;

                hermes_memcpy(&fb_addr,   &fb_tag->framebuffer_addr,   sizeof(uint64_t));
                hermes_memcpy(&fb_pitch,  &fb_tag->framebuffer_pitch,  sizeof(uint32_t));
                hermes_memcpy(&fb_width,  &fb_tag->framebuffer_width,  sizeof(uint32_t));
                hermes_memcpy(&fb_height, &fb_tag->framebuffer_height, sizeof(uint32_t));
                hermes_memcpy(&fb_bpp,    &fb_tag->framebuffer_bpp,    sizeof(uint8_t));

                fb->physical_address = (uintptr_t)fb_addr;
                fb->width            = fb_width;
                fb->height           = fb_height;
                fb->pitch            = fb_pitch;
                fb->bpp              = fb_bpp;
            }
        }

        next_tag = tag_ptr + tag_size;

        {
            uintptr_t addr = (uintptr_t)next_tag;
            uintptr_t rem  = addr & 7ULL;
            if (rem != 0ULL) {
                next_tag += (8ULL - rem);
            }
        }

        tag_ptr = next_tag;
    }

    if (fb->physical_address == 0U ||
        fb->width  == 0U ||
        fb->height == 0U ||
        fb->pitch  == 0U ||
        fb->bpp    == 0U) {
        return false;
    }

    return true;
}

void
hermes_draw_pixel(uint32_t x, uint32_t y, uint32_t color)
{
    uintptr_t  fb_base;
    uint32_t   bytes_per_pixel;
    uintptr_t  byte_offset;
    uint8_t   *pixel_ptr;

    if (x >= g_fb.width || y >= g_fb.height) {
        return;
    }

    fb_base         = g_fb.physical_address;
    bytes_per_pixel = (uint32_t)g_fb.bpp / 8U;
    byte_offset     = (uintptr_t)y * (uintptr_t)g_fb.pitch
                    + (uintptr_t)x * (uintptr_t)bytes_per_pixel;

    pixel_ptr = (uint8_t *)(fb_base + byte_offset);

    if (g_fb.bpp == 32U) {
        *((uint32_t *)pixel_ptr) = color;
    } else if (g_fb.bpp == 24U) {
        pixel_ptr[0] = (uint8_t)( color        & 0xFFU);
        pixel_ptr[1] = (uint8_t)((color >> 8)  & 0xFFU);
        pixel_ptr[2] = (uint8_t)((color >> 16) & 0xFFU);
    } else if (g_fb.bpp == 16U) {
        *((uint16_t *)pixel_ptr) = (uint16_t)(color & 0xFFFFU);
    } else {
        pixel_ptr[0] = (uint8_t)(color & 0xFFU);
    }
}

void
hermes_clear_screen(uint32_t color)
{
    uint32_t row;
    uint32_t col;
    uint8_t *fb_base;

    fb_base = (uint8_t *)(uintptr_t)g_fb.physical_address;

    if (g_fb.bpp == 32U) {
        for (row = 0U; row < g_fb.height; row++) {
            uint32_t *scanline = (uint32_t *)(fb_base + (uintptr_t)row * g_fb.pitch);
            hermes_memset32(scanline, color, (size_t)g_fb.width);
        }
    } else {
        for (row = 0U; row < g_fb.height; row++) {
            for (col = 0U; col < g_fb.width; col++) {
                hermes_draw_pixel(col, row, color);
            }
        }
    }

    hermes_mfence();
}

void
hermes_draw_rect(uint32_t x, uint32_t y,
                 uint32_t w, uint32_t h,
                 uint32_t color)
{
    uint32_t  row;
    uint32_t  col;
    uint32_t  x_end;
    uint32_t  y_end;
    uint8_t  *fb_base;

    if (x >= g_fb.width || y >= g_fb.height) {
        return;
    }

    x_end = x + w;
    y_end = y + h;

    if (x_end > g_fb.width)  { x_end = g_fb.width;  }
    if (y_end > g_fb.height) { y_end = g_fb.height; }

    fb_base = (uint8_t *)(uintptr_t)g_fb.physical_address;

    if (g_fb.bpp == 32U) {
        uint32_t fill_cols = x_end - x;

        for (row = y; row < y_end; row++) {
            uint32_t *scanline_start =
                (uint32_t *)(fb_base + (uintptr_t)row * g_fb.pitch) + x;
            hermes_memset32(scanline_start, color, (size_t)fill_cols);
        }
    } else {
        for (row = y; row < y_end; row++) {
            for (col = x; col < x_end; col++) {
                hermes_draw_pixel(col, row, color);
            }
        }
    }
}

static void
hermes_draw_boot_screen(void)
{
    uint32_t W = g_fb.width;
    uint32_t H = g_fb.height;

    hermes_clear_screen(HERMES_COLOR_BGRA(0x10, 0x14, 0x2E));
    hermes_draw_rect(0U, 0U, W, 48U, HERMES_COLOR_BGRA(0xC0, 0x20, 0x20));

    if (H > 32U) {
        hermes_draw_rect(0U, H - 32U, W, 32U, HERMES_COLOR_BGRA(0x20, 0xA0, 0x40));
    }

    {
        uint32_t panel_w = (W * 4U) / 5U;
        uint32_t panel_h = (H * 3U) / 5U;
        uint32_t panel_x = (W - panel_w) / 2U;
        uint32_t panel_y = 64U;

        hermes_draw_rect(panel_x, panel_y, panel_w, panel_h,
                         HERMES_COLOR_BGRA(0xF0, 0xF0, 0xF4));

        {
            uint32_t inset    = 8U;
            uint32_t quad_w   = (panel_w - inset * 3U) / 2U;
            uint32_t quad_h   = (panel_h - inset * 3U) / 2U;
            uint32_t left_x   = panel_x + inset;
            uint32_t right_x  = panel_x + inset + quad_w + inset;
            uint32_t top_y    = panel_y + inset;
            uint32_t bottom_y = panel_y + inset + quad_h + inset;

            hermes_draw_rect(left_x, top_y, quad_w, quad_h,
                             HERMES_COLOR_BGRA(0xE0, 0x40, 0x40));
            hermes_draw_rect(right_x, top_y, quad_w, quad_h,
                             HERMES_COLOR_BGRA(0x40, 0xC0, 0x60));
            hermes_draw_rect(left_x, bottom_y, quad_w, quad_h,
                             HERMES_COLOR_BGRA(0x30, 0x80, 0xE0));
            hermes_draw_rect(right_x, bottom_y, quad_w, quad_h,
                             HERMES_COLOR_BGRA(0xF0, 0xD0, 0x20));
        }
    }

    {
        uint32_t i;
        uint32_t stripe_len = (W < 480U) ? W : 480U;
        for (i = 0U; i < stripe_len && i < 40U; i++) {
            hermes_draw_pixel(i + 4U, i + 4U, HERMES_COLOR_WHITE);
        }
    }

    hermes_mfence();
}

void HERMES_NORETURN
hermes_main(uint32_t mb2_magic, uint64_t mb2_info_phys)
{
    volatile uint16_t *vga = (volatile uint16_t *)0xB8000;
    vga[0] = 0x0F48;
    vga[1] = 0x0F49;

    bool fb_ok;

    if (0) {
        hermes_panic();
    }

    hermes_memset(&g_fb, 0, sizeof(struct hermes_fb));

    fb_ok = hermes_parse_multiboot2(mb2_info_phys, &g_fb);

    if (!fb_ok) {
        hermes_panic();
    }

    hermes_draw_boot_screen();

    for (;;) {
        __asm__ volatile ("hlt");
    }

    __builtin_unreachable();
}