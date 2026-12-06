#include <nds.h>
#include <fat.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include "model.h"

static u16 *top, *bottom;
static int current = -1, mode, page, reviewed;
static bool revealed, menu = true;
static bool clock_ok;
static unsigned frame;
static const u16 BG = RGB15(2, 4, 7) | BIT(15);
static const u16 FG = RGB15(28, 30, 31) | BIT(15);
static const u16 MUTED = RGB15(17, 21, 25) | BIT(15);
static const u16 BLUE = RGB15(5, 14, 21) | BIT(15);
static const u16 GREEN = RGB15(4, 15, 12) | BIT(15);
static const u16 RED = RGB15(19, 7, 8) | BIT(15);

static void rect(u16 *screen, int x, int y, int w, int h, u16 color) {
    for (int py = y; py < y + h && py < 192; ++py)
        for (int px = x; px < x + w && px < 256; ++px)
            if (py >= 0 && px >= 0) screen[py * 256 + px] = color;
}
static int glyph(u16 *screen, int x, int y, uint32_t code, u16 color, int scale) {
    const Glyph *g = lookup_glyph(code);
    if (!g) return 8 * scale;
    for (int row = 0; row < 16; ++row)
        for (int col = 0; col < g->width; ++col)
            if (g->bits[row * 2 + col / 8] & (0x80 >> (col & 7)))
                rect(screen, x + col * scale, y + row * scale, scale, scale, color);
    return g->width * scale;
}
static void text(u16 *screen, int x, int y, const char *s, u16 color, int scale) {
    while (*s) { uint32_t code = next_utf8(&s); x += glyph(screen, x, y, code, color, scale); }
}
static void center(u16 *screen, int y, const char *s, u16 color) {
    int width = 0; const char *p = s;
    while (*p) { const Glyph *g = lookup_glyph(next_utf8(&p)); width += g ? g->width : 8; }
    text(screen, (256 - width) / 2, y, s, color, 1);
}
static void button(int y, const char *s, u16 color) {
    rect(bottom, 12, y, 232, 34, color); center(bottom, y + 9, s, FG);
}
/* Definition pagination counts glyph widths, never byte offsets into UTF-8. */
static int meaning_pages(const char *s, int selected, bool draw) {
    int x = 16, line = 0;
    while (*s) {
        uint32_t code = next_utf8(&s); const Glyph *g = lookup_glyph(code);
        int w = g ? g->width : 8;
        if (code == '\n' || x + w > 240) { x = 16; ++line; }
        if (code == '\n') continue;
        if (draw && line / 5 == selected) glyph(bottom, x, 30 + (line % 5) * 18, code, FG, 1);
        x += w;
    }
    return line / 5 + 1;
}
static uint32_t now_time(void) { return (uint32_t)time(NULL); }
static void next_card(void) {
    current = select_next(current, mode, now_time()); revealed = false; page = 0;
}
static void draw(void) {
    rect(top, 0, 0, 256, 192, BG); rect(bottom, 0, 0, 256, 192, BG);
    text(top, 14, 10, "WORDDS  /  CET-6", FG, 1);
    char buf[96];
    snprintf(buf, sizeof(buf), "%s  %d词", deck_label, word_count);
    text(top, 14, 32, buf, MUTED, 1);
    int due = 0, unseen = 0, trouble = 0;
    uint32_t now = now_time();
    for (int i = 0; i < word_count; ++i) {
        Progress *s = &progress[i];
        if (!s->correct && !s->wrong) ++unseen;
        else if (s->due <= now) ++due;
        if (s->wrong && s->level == 0) ++trouble;
    }
    if (menu) {
        center(top, 74, "每天一点，记得更牢", FG);
        snprintf(buf, sizeof(buf), "到期 %d   未学 %d", due, unseen); center(top, 110, buf, MUTED);
        snprintf(buf, sizeof(buf), "待重练 %d   本次已练 %d", trouble, reviewed); center(top, 136, buf, MUTED);
        center(bottom, 8, "选择学习模式", FG);
        button(34, "A  开始 / 继续学习", BLUE);
        button(80, "X  错词重练", RED);
        button(126, "START  保存进度", GREEN);
    } else if (current < 0) {
        center(top, 84, mode ? "错词已经练完了" : "本轮到期词已完成", FG);
        center(top, 118, mode ? "返回菜单继续学习" : "可稍后回来复习错词", MUTED);
        button(66, "B  返回菜单", BLUE);
    } else {
        snprintf(buf, sizeof(buf), "%s  ·  本次 %d", mode ? "错词重练" : "学习", reviewed);
        text(top, 14, 58, buf, MUTED, 1);
        const char *w = words[current].word;
        int len = strlen(w), scale = len <= 28 ? 2 : 1;
        int columns = scale == 2 ? 14 : 28, rows = (len + columns - 1) / columns;
        for (int row = 0; row < rows; ++row) {
            char part[29]; int n = len - row * columns; if (n > columns) n = columns;
            memcpy(part, w + row * columns, n); part[n] = 0;
            text(top, (256 - n * 8 * scale) / 2, 86 + row * 16 * scale, part, FG, scale);
        }
        if (rows <= 2) {
            snprintf(buf, sizeof(buf), "记住 %u次   忘记 %u次", progress[current].correct, progress[current].wrong);
            center(top, 164, buf, MUTED);
        }
        if (!revealed) {
            center(bottom, 28, "先回忆一下它的意思", MUTED);
            button(70, "A  查看释义", BLUE);
            center(bottom, 132, "B 返回菜单", MUTED);
        } else {
            int pages = meaning_pages(words[current].meaning, page, true);
            snprintf(buf, sizeof(buf), "释义 %d/%d   上下键翻页", page + 1, pages);
            text(bottom, 14, 6, buf, MUTED, 1);
            rect(bottom, 12, 132, 112, 34, RED); text(bottom, 24, 141, "Y 不认识", FG, 1);
            rect(bottom, 132, 132, 112, 34, GREEN); text(bottom, 144, 141, "A 认识", FG, 1);
        }
    }
    const char *status = !storage_ok ? "存储不可用：本次不能保存" :
                         !save_ok ? "保存失败：START 重试" :
                         !clock_ok ? "请校准主机日期以正常复习" : "进度已保存";
    text(bottom, 8, 175, status, MUTED, 1);
}
static void grade(bool remembered) {
    grade_word(current, remembered, now_time()); ++reviewed;
    save_progress(); next_card();
}
int main(void) {
    videoSetMode(MODE_5_2D); videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG); vramSetBankC(VRAM_C_SUB_BG);
    int a = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    int b = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    top = bgGetGfxPtr(a); bottom = bgGetGfxPtr(b); lcdMainOnTop();
    storage_ok = fatInitDefault();
    clock_ok = now_time() >= 1577836800u;
    if (!load_deck()) {
        rect(top, 0, 0, 256, 192, BG); rect(bottom, 0, 0, 256, 192, BG);
        center(bottom, 70, "词库加载失败", FG);
        while (pmMainLoop()) swiWaitForVBlank();
        return 1;
    }
    load_progress(); save_progress(); draw();
    while (pmMainLoop()) {
        swiWaitForVBlank(); ++frame; scanKeys();
        int k = keysDown() | (keysDownRepeat() & (KEY_UP | KEY_DOWN)); bool changed = false;
        touchPosition t; touchRead(&t);
        if (keysDown() & KEY_TOUCH) {
            if (menu && t.px >= 12 && t.px < 244) {
                if (t.py >= 34 && t.py < 68) k |= KEY_A;
                else if (t.py >= 80 && t.py < 114) k |= KEY_X;
                else if (t.py >= 126 && t.py < 160) k |= KEY_START;
            } else if (!menu && current < 0 && t.py >= 66 && t.py < 100) k |= KEY_B;
            else if (!menu && current >= 0 && !revealed && t.py >= 70 && t.py < 104) k |= KEY_A;
            else if (!menu && current >= 0 && revealed && t.py >= 132 && t.py < 166) {
                if (t.px >= 12 && t.px < 124) k |= KEY_Y;
                if (t.px >= 132 && t.px < 244) k |= KEY_A;
            }
        }
        if (k & KEY_START) { save_progress(); changed = true; }
        else if (k & KEY_B) { menu = true; save_progress(); changed = true; }
        else if (menu && (k & (KEY_A | KEY_X))) {
            mode = (k & KEY_X) ? 1 : 0; menu = false; current = -1; next_card(); changed = true;
        } else if (!menu && current >= 0) {
            if (!revealed && (k & KEY_A)) { revealed = true; changed = true; }
            else if (revealed && (k & KEY_Y)) { grade(false); changed = true; }
            else if (revealed && (k & KEY_A)) { grade(true); changed = true; }
            else if (revealed && (k & KEY_DOWN)) {
                int pages = meaning_pages(words[current].meaning, page, false);
                page = (page + 1) % pages; changed = true;
            } else if (revealed && (k & KEY_UP)) {
                int pages = meaning_pages(words[current].meaning, page, false);
                page = (page + pages - 1) % pages; changed = true;
            }
        }
        if (changed || (frame % 1800 == 0 && (menu || current < 0))) draw();
    }
    save_progress();
    return 0;
}
