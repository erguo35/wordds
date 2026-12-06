#include <nds.h>
#include <fat.h>
#include <stdio.h>
#include <time.h>
#include <string.h>
#include "model.h"
enum Screen { CHOOSE, HOME, STUDY, BOOK, BOOK_CARD, STORAGE };
static enum Screen screen = CHOOSE, help_return = CHOOSE;
static u16 *top, *bottom;
static int current = -1, page, reviewed, book_cursor, review_remaining;
static bool revealed, book_review, storage_writable;
static int book_list[MAX_WORDS], book_count;
static const u16 BG = RGB15(2,4,7) | BIT(15), FG = RGB15(28,30,31) | BIT(15);
static const u16 MUTED = RGB15(17,21,25) | BIT(15), BLUE = RGB15(5,14,21) | BIT(15);
static const u16 GREEN = RGB15(4,15,12) | BIT(15), RED = RGB15(19,7,8) | BIT(15);
static uint32_t now_time(void) { return (uint32_t)time(NULL); }
static void rect(u16 *s, int x, int y, int w, int h, u16 color) {
    for (int py = y; py < y+h && py < 192; ++py)
        for (int px = x; px < x+w && px < 256; ++px)
            if (py >= 0 && px >= 0) s[py*256+px] = color;
}
static int glyph(u16 *s, int x, int y, uint32_t code, u16 color, int scale) {
    const Glyph *g = lookup_glyph(code); if (!g) return 8*scale;
    for (int row=0; row<16; ++row) for (int col=0; col<g->width; ++col)
        if (g->bits[row*2+col/8] & (0x80>>(col&7)))
            rect(s,x+col*scale,y+row*scale,scale,scale,color);
    return g->width*scale;
}
static int width(const char *s) {
    int n=0; while (*s) { const Glyph *g=lookup_glyph(next_utf8(&s)); n+=g?g->width:8; } return n;
}
static void text(u16 *s,int x,int y,const char *p,u16 color,int scale) {
    while (*p) x+=glyph(s,x,y,next_utf8(&p),color,scale);
}
static void clipped(u16 *s,int x,int y,const char *p,int right,u16 color) {
    while (*p) {
        uint32_t code=next_utf8(&p); const Glyph *g=lookup_glyph(code); int w=g?g->width:8;
        if (x+w>right) break;
        x+=glyph(s,x,y,code,color,1);
    }
}
static void center(u16 *s,int y,const char *p,u16 color) { text(s,(256-width(p))/2,y,p,color,1); }
static void button(int y,const char *p,u16 color) { rect(bottom,12,y,232,34,color); center(bottom,y+9,p,FG); }
static void half_buttons(const char *left,const char *right) {
    rect(bottom,12,132,112,32,RED); rect(bottom,132,132,112,32,GREEN);
    text(bottom,20,140,left,FG,1); text(bottom,140,140,right,FG,1);
}
static int meaning_pages(const char *s,int selected,bool paint) {
    int x=16,line=0;
    while (*s) {
        uint32_t code=next_utf8(&s); const Glyph *g=lookup_glyph(code); int w=g?g->width:8;
        if (code=='\n'||x+w>240) { x=16; ++line; }
        if (code=='\n') continue;
        if (paint&&line/5==selected) glyph(bottom,x,30+(line%5)*18,code,FG,1);
        x+=w;
    }
    return line/5+1;
}
static void rebuild_book(void) {
    book_count=0;
    for (int i=0;i<word_count;++i) if (progress[i].marked) book_list[book_count++]=i;
    if (book_cursor>=book_count) book_cursor=book_count-1;
    if (book_cursor<0) book_cursor=0;
}
static void draw_word(const char *s) {
    int scale=width(s)<=112?2:1;
    int row=0; const char *p=s;
    while (*p&&row<4) {
        char line[64]; int n=0,w=0;
        while (*p&&n<63) {
            const char *after=p; uint32_t code=next_utf8(&after);
            const Glyph *g=lookup_glyph(code); int next=g?g->width:8;
            if ((w+next)*scale>224) break;
            while (p<after&&n<63) line[n++]=*p++;
            w+=next;
        }
        if (!n) break;
        line[n]=0; text(top,(256-w*scale)/2,82+row*16*scale,line,FG,scale); ++row;
    }
}
static void status_line(void) {
    const char *s=!storage_ok?"未连接存储：进度仅本次有效":
        !storage_writable||!save_ok?"保存失败：主页查看存储说明":
        progress_dirty?"进度待保存：START 保存":"存储正常，进度已保存";
    /* Chinese status remains a fixed 16px grid. */
    clipped(bottom,8,175,s,248,MUTED);
}
static void draw(void) {
    char buf[128];
    rect(top,0,0,256,192,BG); rect(bottom,0,0,256,192,BG);
    text(top,14,8,"WORDDS 2.0",FG,1);
    if (screen==STORAGE) {
        center(top,48,"模拟器保存设置",FG);
        center(top,80,"启用可写的虚拟SD卡",MUTED);
        center(top,108,"设置后重新启动程序",MUTED);
        center(top,148,"R4 请检查卡的读写状态",MUTED);
        text(bottom,12,8,"Config > Emu settings",FG,1);
        text(bottom,12,30,"DLDI",FG,1);
        text(bottom,12,52,"启用DLDI及文件夹同步",FG,1);
        text(bottom,12,74,"关闭只读，选择本地文件夹",FG,1);
        button(104,"A  重新检测存储",BLUE);
        text(bottom,14,148,"B 返回    START 保存",MUTED,1);
        status_line(); return;
    }
    if (screen==CHOOSE) {
        center(top,56,"请选择学习词库",FG);
        center(top,88,"四级 / 六级独立记录",MUTED);
        center(top,116,"错词自动收录，可随时重练",MUTED);
        snprintf(buf,sizeof(buf),"四级 %u词   六级 %u词",builtin_decks[0].count,builtin_decks[1].count);
        center(top,148,buf,MUTED);
        button(28,"A  四级词汇",BLUE); button(74,"X  六级词汇",GREEN); button(120,"Y  存储说明",RED);
        status_line(); return;
    }
    snprintf(buf,sizeof(buf),"%s  %d词%s",deck_label,word_count,deck_is_complete()?"":"（示例）");
    text(top,14,32,buf,MUTED,1);
    if (screen==HOME) {
        int due=0,unseen=0; uint32_t now=now_time();
        for (int i=0;i<word_count;++i) {
            if (!progress[i].correct&&!progress[i].wrong) ++unseen;
            else if (progress[i].due<=now) ++due;
        }
        snprintf(buf,sizeof(buf),"到期 %d   未学 %d",due,unseen); center(top,76,buf,FG);
        snprintf(buf,sizeof(buf),"错词本 %d词",count_marked()); center(top,106,buf,FG);
        snprintf(buf,sizeof(buf),"本次已练 %d词",reviewed); center(top,134,buf,MUTED);
        center(top,170,"L / R 切换词库",MUTED);
        button(28,"A  开始 / 继续学习",BLUE); button(74,"X  我的错词本",RED); button(120,"Y  存储说明",GREEN);
    } else if (screen==BOOK) {
        center(top,70,"我的错词本",FG);
        snprintf(buf,sizeof(buf),"共 %d词",book_count); center(top,102,buf,FG);
        center(top,134,"答错自动加入，答对仍保留",MUTED);
        center(top,166,"Y 手动移出   B 返回",MUTED);
        if (!book_count) {
            center(bottom,38,"错词本还是空的",FG); center(bottom,72,"学习时答错会自动收录",MUTED); button(122,"B  返回主页",BLUE);
        } else {
            int first=(book_cursor/5)*5;
            snprintf(buf,sizeof(buf),"第 %d/%d 页",first/5+1,(book_count+4)/5); center(bottom,5,buf,MUTED);
            for (int row=0;row<5&&first+row<book_count;++row) {
                if (first+row==book_cursor) rect(bottom,12,27+row*19,232,18,BLUE);
                clipped(bottom,20,28+row*19,words[book_list[first+row]].word,236,FG);
            }
            half_buttons("A 查看","X 重练");
        }
    } else if (current<0) {
        center(top,86,book_review?"本轮错词重练完成":"本轮学习完成",FG);
        center(top,120,"错词会保留在错词本中",MUTED); button(72,"B  返回主页",BLUE);
    } else {
        snprintf(buf,sizeof(buf),"%s  本次 %d",screen==BOOK_CARD?"错词浏览":book_review?"错词重练":"学习",reviewed);
        text(top,14,57,buf,MUTED,1); draw_word(words[current].word);
        snprintf(buf,sizeof(buf),"记住 %u次  忘记 %u次",progress[current].correct,progress[current].wrong);
        center(top,150,buf,MUTED);
        center(top,173,progress[current].marked?"X 移出错词本":"X 加入错词本",MUTED);
        if (screen==BOOK_CARD||revealed) {
            int pages=meaning_pages(words[current].meaning,page,true);
            snprintf(buf,sizeof(buf),"释义 %d/%d  上下翻页",page+1,pages); text(bottom,14,5,buf,MUTED,1);
            if (screen==BOOK_CARD) half_buttons("L 上一个","R 下一个");
            else half_buttons("Y 不认识","A 认识");
        } else {
            center(bottom,30,"先回忆一下它的意思",MUTED); button(72,"A  查看释义",BLUE); center(bottom,132,"B 返回主页",MUTED);
        }
    }
    status_line();
}
static void next_card(void) {
    if (book_review&&review_remaining<=0) current=-1;
    else current=select_next(current,book_review?1:0,now_time());
    revealed=false; page=0;
}
static void grade(bool remembered) {
    grade_word(current,remembered,now_time()); ++reviewed;
    if (book_review) --review_remaining;
    save_progress(); next_card();
}
static void open_help(void) { help_return=screen; screen=STORAGE; }
static int touch_action(int x,int y) {
    if (x<12||x>=244) return 0;
    if (screen==CHOOSE||screen==HOME) {
        if (y>=28&&y<62) return KEY_A;
        if (y>=74&&y<108) return KEY_X;
        if (y>=120&&y<154) return KEY_Y;
    } else if (screen==STORAGE&&y>=104&&y<138) return KEY_A;
    else if (screen==BOOK) {
        if (!book_count&&y>=122&&y<156) return KEY_B;
        int row=(y-27)/19,first=(book_cursor/5)*5;
        if (book_count&&y>=27&&y<122&&first+row<book_count) { book_cursor=first+row; return 0; }
        if (book_count&&y>=132&&y<164) return x<124?KEY_A:x>=132?KEY_X:0;
    } else if ((screen==STUDY||screen==BOOK_CARD)&&current<0&&y>=72&&y<106) return KEY_B;
    else if (screen==STUDY&&!revealed&&y>=72&&y<106) return KEY_A;
    else if ((screen==BOOK_CARD||revealed)&&y>=132&&y<164) {
        if (x<124) return screen==BOOK_CARD?KEY_L:KEY_Y;
        if (x>=132) return screen==BOOK_CARD?KEY_R:KEY_A;
    }
    return 0;
}
int main(void) {
    videoSetMode(MODE_5_2D); videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG); vramSetBankC(VRAM_C_SUB_BG);
    int a=bgInit(3,BgType_Bmp16,BgSize_B16_256x256,0,0),b=bgInitSub(3,BgType_Bmp16,BgSize_B16_256x256,0,0);
    top=bgGetGfxPtr(a); bottom=bgGetGfxPtr(b); lcdMainOnTop(); draw();
    storage_ok=fatInitDefault(); storage_writable=probe_storage(); draw();
    while (pmMainLoop()) {
        swiWaitForVBlank(); scanKeys();
        int k=keysDown()|(keysDownRepeat()&(KEY_UP|KEY_DOWN)); bool changed=k!=0;
        if (keysDown()&KEY_TOUCH) { touchPosition t; touchRead(&t); k|=touch_action(t.px,t.py); changed=true; }
        if (k&KEY_START) { if (storage_ok) storage_writable=probe_storage(); save_progress(); }
        else if (screen==STORAGE) {
            if (k&KEY_B) screen=help_return;
            else if (k&KEY_A) {
                if (!storage_ok) storage_ok=fatInitDefault();
                storage_writable=probe_storage(); if (current_level) save_progress();
            }
        } else if (screen==CHOOSE) {
            if (k&KEY_Y) open_help();
            else if (k&(KEY_A|KEY_X)) {
                center(bottom,158,"正在读取进度…",MUTED);
                if (activate_deck(k&KEY_X?6:4)) {
                    screen=HOME; reviewed=0;
                    if (storage_ok) { storage_writable=probe_storage(); save_progress(); }
                }
            }
        } else if (screen==HOME) {
            if (k&(KEY_L|KEY_R|KEY_B)) { save_progress(); screen=CHOOSE; }
            else if (k&KEY_Y) open_help();
            else if (k&KEY_X) { rebuild_book(); screen=BOOK; }
            else if (k&KEY_A) { book_review=false; current=-1; next_card(); screen=STUDY; }
        } else if (screen==BOOK) {
            if (k&KEY_B) screen=HOME;
            else if (book_count) {
                if (k&KEY_UP) book_cursor=(book_cursor+book_count-1)%book_count;
                else if (k&KEY_DOWN) book_cursor=(book_cursor+1)%book_count;
                else if (k&KEY_Y) { mark_word(book_list[book_cursor],false); save_progress(); rebuild_book(); }
                else if (k&KEY_X) { book_review=true; review_remaining=book_count; current=-1; next_card(); screen=STUDY; }
                else if (k&KEY_A) { current=book_list[book_cursor]; page=0; screen=BOOK_CARD; }
            }
        } else if (screen==STUDY||screen==BOOK_CARD) {
            if (k&KEY_B) { save_progress(); if (screen==BOOK_CARD) { rebuild_book(); screen=BOOK; } else screen=HOME; }
            else if (current>=0) {
                if (k&KEY_X) { mark_word(current,!progress[current].marked); save_progress(); }
                else if (screen==BOOK_CARD&&(k&(KEY_L|KEY_R))) {
                    current=notebook_next(current,k&KEY_L?-1:1); page=0;
                } else if ((revealed||screen==BOOK_CARD)&&(k&(KEY_UP|KEY_DOWN))) {
                    int pages=meaning_pages(words[current].meaning,page,false);
                    page=(page+pages+(k&KEY_UP?-1:1))%pages;
                } else if (screen==STUDY) {
                    if (!revealed&&(k&KEY_A)) revealed=true;
                    else if (revealed&&(k&KEY_Y)) grade(false);
                    else if (revealed&&(k&KEY_A)) grade(true);
                }
            }
        }
        if (changed) draw();
    }
    save_progress(); return 0;
}
