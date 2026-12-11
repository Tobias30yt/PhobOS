#include "gui_icons.h"
#include "framebuffer.h"

static void line(int x0, int y0, int x1, int y1, uint32_t color) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    for (;;) {
        put_pixel_rgb(x0, y0, color);
        if (x0 == x1 && y0 == y1)
            break;
        int doubled = error * 2;
        if (doubled >= dy) {
            error += dy;
            x0 += sx;
        }
        if (doubled <= dx) {
            error += dx;
            y0 += sy;
        }
    }
}

static void circle(int cx, int cy, int radius, uint32_t color, int filled) {
    int radius_squared = radius * radius;
    int inner_squared = (radius - 2) * (radius - 2);
    for (int y = -radius; y <= radius; y++)
        for (int x = -radius; x <= radius; x++) {
            int distance = x * x + y * y;
            if (distance <= radius_squared && (filled || distance >= inner_squared))
                put_pixel_rgb(cx + x, cy + y, color);
        }
}

uint32_t gui_app_icon_color(int app) {
    static const uint32_t colors[] = {0, 0x4d9cff, 0xf4b942, 0x9a83ff, 0x42c68a, 0x56c5dc,
                                      0xf08b58, 0x64b5f6, 0x65ce9b, 0x8f9bff};
    return app >= 1 && app <= 9 ? colors[app] : 0x4d9cff;
}

void gui_app_icon(int app, int x, int y, int size, uint32_t color) {
    if (size < 8)
        return;
    int inset = size / 5;
    int left = x + inset, right = x + size - inset - 1;
    int top = y + inset, bottom = y + size - inset - 1;
    int cx = x + size / 2, cy = y + size / 2;
    if (app == 1) {
        int bar = size / 5;
        fill_rect(left + 1, top + bar, right - left - 1, bottom - top - bar, 0x101a2a);
        fill_rect(left + 1, top + 1, right - left - 1, bar - 1, color);
        for (int dot = 0; dot < 3; dot++)
            circle(left + 4 + dot * (size / 9), top + bar / 2, 1, 0xf4f7fb, 1);
        line(left + size / 5, cy, cx - 1, cy + size / 8, 0xf5f8fc);
        line(cx - 1, cy + size / 8, left + size / 5, cy + size / 4, 0xf5f8fc);
        fill_rect(cx, cy + size / 4 - 1, size / 4, 2, color);
    } else if (app == 2) {
        int tab = size / 4;
        fill_rect(left + 1, top + 1, tab, size / 7, color);
        fill_rect(left + 1, top + size / 7, right - left - 1, bottom - top - size / 7,
                  color);
        line(left + 1, top + size / 7, right - 1, top + size / 7, 0xffe6a3);
        line(left + 1, top + size / 7, left + 1, bottom - 1, 0xffe6a3);
    } else if (app == 3) {
        int outer = size * 3 / 8;
        for (int arm = 0; arm < 8; arm++) {
            int ex = cx, ey = cy;
            switch (arm) {
            case 0: ey -= outer; break;
            case 1: ex += outer * 7 / 10; ey -= outer * 7 / 10; break;
            case 2: ex += outer; break;
            case 3: ex += outer * 7 / 10; ey += outer * 7 / 10; break;
            case 4: ey += outer; break;
            case 5: ex -= outer * 7 / 10; ey += outer * 7 / 10; break;
            case 6: ex -= outer; break;
            default: ex -= outer * 7 / 10; ey -= outer * 7 / 10; break;
            }
            line(cx, cy, ex, ey, color);
        }
        circle(cx, cy, size * 3 / 10, color, 0);
        circle(cx, cy, size / 8, color, 1);
        circle(cx, cy, size / 16, 0x222b38, 1);
    } else if (app == 4) {
        int radius = size / 3;
        circle(cx, cy, radius, color, 1);
        int px = cx - radius / 3, py = cy - radius / 2;
        line(px, py, px, cy + radius / 3, 0xffffff);
        line(px, py, cx + radius / 2, cy + radius / 2, 0xffffff);
        line(cx + radius / 2, cy + radius / 2, cx + radius / 2, cy - radius / 3, 0xffffff);
        line(cx + radius / 2, cy - radius / 3, cx + radius, cy - radius / 3, 0xffffff);
    } else if (app == 5) {
        int radius = size * 3 / 8;
        circle(cx, cy, radius, color, 0);
        line(cx - radius, cy, cx + radius, cy, color);
        line(cx, cy - radius, cx, cy + radius, color);
        line(cx - radius * 3 / 4, cy - radius / 2, cx + radius * 3 / 4, cy - radius / 2,
             color);
        line(cx - radius * 3 / 4, cy + radius / 2, cx + radius * 3 / 4, cy + radius / 2,
             color);
        for (int dy = -radius + 2; dy < radius - 1; dy++)
            put_pixel_rgb(cx + dy / 3, cy + dy, color);
        for (int dy = -radius + 2; dy < radius - 1; dy++)
            put_pixel_rgb(cx - dy / 3, cy + dy, color);
    } else if (app == 7) {
        fill_rect(left, top, right - left + 1, bottom - top + 1, color);
        fill_rect(left + 2, top + 2, right - left - 3, size / 6, 0x17212e);
        int step = (right - left) / 3;
        for (int row = 0; row < 3; row++)
            for (int col = 0; col < 3; col++)
                fill_rect(left + 2 + col * step, cy + row * (size / 8), 2, 2, 0xffffff);
    } else if (app == 8) {
        line(left, top, left, bottom, color);
        line(left, bottom, right, bottom, color);
        line(left + 1, cy, cx - 2, cy, color);
        line(cx - 2, cy, cx, top, color);
        line(cx, top, cx + 2, bottom - 2, color);
        line(cx + 2, bottom - 2, right, cy, color);
    } else if (app == 6) {
        fill_rect(left + 1, top + size / 3, right - left - 1, size / 2, color);
        line(left + 1, top + size / 3, right - 1, top + size / 3, 0xffffff);
        line(left + 1, top + size / 3, left + 1, bottom - 1, 0xffffff);
        line(right - 1, top + size / 3, right - 1, bottom - 1, 0xffffff);
        circle(cx, top + size / 5, size / 8, color, 0);
    } else if (app == 9) {
        int radius = size * 3 / 8;
        circle(cx, cy, radius, color, 0);
        line(cx, cy, cx, cy - radius + 2, 0xffffff);
        line(cx, cy, cx + radius / 2, cy + radius / 3, 0xffffff);
        circle(cx, cy, size / 16, color, 1);
    }
}
