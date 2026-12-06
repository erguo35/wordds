#include <nds.h>
#include <fat.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "model.h"
#include "voice.h"
#include "credit.h"
enum Screen { CHOOSE, HOME, STUDY, BOOK, BOOK_CARD, STORAGE, DICT_SEARCH, DICT_DETAIL, SETTINGS, RESET_CONFIRM };
static enum Screen screen = CHOOSE, help_return = CHOOSE;
static enum Screen dictionary_return = CHOOSE;
static u16 *top, *bottom;
static int current = -1, page, book_cursor, review_remaining;
static bool revealed, book_review, storage_writable;
static int book_list[MAX_WORDS], book_count;
static char dictionary_query[64];
static int dictionary_first, dictionary_hits, dictionary_cursor, dictionary_page;
static int voice_message_frames;
static int clock_frames;
static char clock_date[11]="---- -- --",clock_time[9]="--:--:--";
static const u16 BG = RGB15(2,4,7) | BIT(15), FG = RGB15(28,30,31) | BIT(15);
static const u16 MUTED = RGB15(17,21,25) | BIT(15), BLUE = RGB15(5,14,21) | BIT(15);
static const u16 GREEN = RGB15(4,15,12) | BIT(15), RED = RGB15(19,7,8) | BIT(15);
static void rect(u16 *s, int x, int y, int w, int h, u16 color) {
    for (int py = y; py < y+h && py < 192; ++py)
        for (int px = x; px < x+w && px < 256; ++px)
            if (py >= 0 && px >= 0) s[py*256+px] = color;
}
static const unsigned char clock_digits[12][7]={
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},
    {14,17,1,2,4,8,31},{30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14},{14,17,17,15,1,1,14},
    {0,0,0,31,0,0,0},{0,4,4,0,4,4,0}
};
static bool synchronize_device_clock(void) {
    char date[11]="---- -- --",hours[9]="--:--:--";uint32_t day=0;
    time_t stamp=time(NULL);struct tm *local=stamp==(time_t)-1?NULL:localtime(&stamp);
    if (local&&local->tm_year>=70&&local->tm_year<=299&&local->tm_mon>=0&&local->tm_mon<12&&
        local->tm_mday>=1&&local->tm_mday<=31&&local->tm_hour>=0&&local->tm_hour<24&&
        local->tm_min>=0&&local->tm_min<60&&local->tm_sec>=0&&local->tm_sec<60) {
        day=(uint32_t)(local->tm_year+1900)*10000u+(uint32_t)(local->tm_mon+1)*100u+(uint32_t)local->tm_mday;
        set_calendar_day(day);
        if (calendar_day_key()) {
            strftime(date,sizeof(date),"%Y-%m-%d",local);strftime(hours,sizeof(hours),"%H:%M:%S",local);
        } else day=0;
    }
    set_calendar_day(day);
    bool changed=strcmp(date,clock_date)||strcmp(hours,clock_time);
    memcpy(clock_date,date,sizeof(date));memcpy(clock_time,hours,sizeof(hours));return changed;
}
static void clock_text(int y,const char *label,u16 color) {
    int x=248-((int)strlen(label)*6-1);
    for (;*label;++label,x+=6) {
        int digit=*label>='0'&&*label<='9'?*label-'0':*label=='-'?10:*label==':'?11:-1;
        if (digit<0) continue;
        for (int row=0;row<7;++row) for (int col=0;col<5;++col)
            if (clock_digits[digit][row]&(1u<<(4-col))) rect(top,x+col,y+row,1,1,color);
    }
}
static void draw_device_clock(void) {
    rect(top,184,2,65,25,BG);clock_text(4,clock_date,MUTED);clock_text(16,clock_time,FG);
}
static void draw_maker_credit(void) {
    for (int y=0;y<MAKER_HEIGHT;++y) for (int x=0;x<MAKER_WIDTH;++x)
        if (maker_credit_bits[y*MAKER_STRIDE+x/8]&(0x80>>(x&7)))
            rect(top,256-8-MAKER_WIDTH+x,192-4-MAKER_HEIGHT+y,1,1,MUTED);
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
static void menu_button(int y,const char *p,u16 color) { rect(bottom,12,y,232,28,color); center(bottom,y+6,p,color==BG?MUTED:FG); }
static void half_buttons(const char *left,const char *right) {
    rect(bottom,12,144,112,24,RED); rect(bottom,132,144,112,24,GREEN);
    text(bottom,20,148,left,FG,1); text(bottom,140,148,right,FG,1);
}
static bool word_screen(void) {
    return screen==DICT_DETAIL||((screen==STUDY||screen==BOOK_CARD)&&current>=0);
}
static void voice_button(void) {
    rect(bottom,12,120,232,20,BLUE);center(bottom,122,"SELECT 英式发音",FG);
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
static int draw_word(const char *s) {
    int scale=width(s)<=112?2:1;
    int row=0; const char *p=s;
    while (*p&&row<3) {
        char line[64]; int n=0,w=0;
        while (*p&&n<63) {
            const char *after=p; uint32_t code=next_utf8(&after);
            const Glyph *g=lookup_glyph(code); int next=g?g->width:8;
            if ((w+next)*scale>224) break;
            while (p<after&&n<63) line[n++]=*p++;
            w+=next;
        }
        if (!n) break;
        line[n]=0; text(top,(256-w*scale)/2,76+row*16*scale,line,FG,scale); ++row;
    }
    return 76+row*16*scale;
}
static int ipa_advance(uint32_t code) {
    if (code>=0x300&&code<=0x36f) return 0;
    const Glyph *g=lookup_glyph(code);return g?g->width:8;
}
static void draw_phonetic(const char *word,int y) {
    const DictEntry *entry=dictionary_exact(word);
    if (!entry||!entry->phonetic||!*entry->phonetic) return;
    const char *p=entry->phonetic;
    for (int row=0;*p&&row<2&&y+row*16<=138;++row) {
        const char *end=p;int length=0;
        while (*end) {
            const char *next=end;int advance=ipa_advance(next_utf8(&next));
            if (length+advance>224) break;
            length+=advance;end=next;
        }
        if (end==p) break;
        int x=(256-length)/2,previous_center=x;
        while (p<end) {
            uint32_t code=next_utf8(&p);int advance=ipa_advance(code);
            if (!advance) glyph(top,previous_center-8,y+row*16,code,MUTED,1);
            else { glyph(top,x,y+row*16,code,MUTED,1);previous_center=x+advance/2;x+=advance; }
        }
    }
}
static void dictionary_refresh(void) {
    dictionary_bounds(dictionary_query,&dictionary_first,&dictionary_hits);
    dictionary_cursor=0;dictionary_page=0;
}
static void dictionary_open(void) {
    dictionary_return=screen;dictionary_query[0]=0;dictionary_refresh();screen=DICT_SEARCH;
}
static void dictionary_type(char c) {
    size_t n=strlen(dictionary_query);
    if (n<sizeof(dictionary_query)-1&&(c!=' '||n)) {
        dictionary_query[n]=c;dictionary_query[n+1]=0;dictionary_refresh();
    }
}
static void keyboard_key(int x,int y,int w,const char *label,u16 color) {
    rect(bottom,x,y,w,24,color);text(bottom,x+(w-width(label))/2,y+4,label,FG,1);
}
static void draw_keyboard(void) {
    center(bottom,2,"点击输入  A查看 X退格",MUTED);
    const char *rows[]={"qwertyuiop","asdfghjkl","zxcvbnm"};
    const int starts[]={8,20,44};
    for (int r=0;r<3;++r) for (unsigned c=0;c<strlen(rows[r]);++c) {
        char label[2]={rows[r][c],0};keyboard_key(starts[r]+(int)c*24,24+r*26,22,label,BLUE);
    }
    const char *extra[]={"-","'","空格","退格"};
    for (int i=0;i<4;++i) keyboard_key(8+i*60,102,56,extra[i],BLUE);
    const char *controls[]={"上","下","查看","清空","返回"};
    for (int i=0;i<5;++i) keyboard_key(8+i*48,136,44,controls[i],i==2?GREEN:BLUE);
    center(bottom,173,"离线查词，不改变学习进度",MUTED);
}
static int dictionary_touch(int x,int y) {
    const char *rows[]={"qwertyuiop","asdfghjkl","zxcvbnm"};const int starts[]={8,20,44};
    for (int row=0;row<3;++row) {
        if (y>=24+row*26&&y<48+row*26&&x>=starts[row]) {
            int col=(x-starts[row])/24;
            if (col<(int)strlen(rows[row])&&x<starts[row]+col*24+22) dictionary_type(rows[row][col]);
            return 0;
        }
    }
    if (y>=102&&y<126&&x>=8&&x<244) {
        int col=(x-8)/60;if (x>=8+col*60+56) return 0;
        if (col==0) dictionary_type('-');else if (col==1) dictionary_type('\'');
        else if (col==2) dictionary_type(' ');else return KEY_X;
    }
    if (y>=136&&y<160&&x>=8&&x<244) {
        int col=(x-8)/48;const int actions[]={KEY_UP,KEY_DOWN,KEY_A,KEY_Y,KEY_B};
        if (col<5&&x<8+col*48+44) return actions[col];
    }
    return 0;
}
static void draw_dictionary(void) {
    char buf[96];
    if (screen==DICT_SEARCH) {
        center(top,32,"离线英汉词典",FG);
        rect(top,12,54,232,23,BLUE);
        const char *tail=dictionary_query;while (*tail&&width(tail)>216) ++tail;
        text(top,18,57,*dictionary_query?tail:"输入英文单词…",*dictionary_query?FG:MUTED,1);
        if (*dictionary_query) snprintf(buf,sizeof(buf),"匹配 %d词  上下选择",dictionary_hits);
        else snprintf(buf,sizeof(buf),"共 %u词  输入字母筛选",builtin_dictionary_count);
        center(top,80,buf,MUTED);
        if (!dictionary_hits) center(top,127,"没有匹配的词条",MUTED);
        else {
            int first=(dictionary_cursor/5)*5;
            for (int row=0;row<5&&first+row<dictionary_hits;++row) {
                const DictEntry *entry=dictionary_get(dictionary_first+first+row);
                if (first+row==dictionary_cursor) rect(top,12,98+row*17,232,17,BLUE);
                if (entry) clipped(top,18,99+row*17,entry->word,238,FG);
            }
        }
        draw_keyboard();
    } else {
        const DictEntry *entry=dictionary_get(dictionary_first+dictionary_cursor);
        if (!entry) return;
        text(top,14,32,"词典释义 / 英式音标",MUTED,1);
        int word_end=draw_word(entry->word);draw_phonetic(entry->word,word_end+4);
        center(top,151,"上 / 下 翻页   B 返回",MUTED);
        center(top,173,"L / R 上一个 / 下一个",MUTED);
        int pages=meaning_pages(entry->meaning,dictionary_page,true);
        snprintf(buf,sizeof(buf),"释义 %d/%d",dictionary_page+1,pages);text(bottom,14,5,buf,MUTED,1);
        half_buttons("L 上一个","R 下一个");
        voice_button();
        clipped(bottom,8,175,voice_message_frames?voice_status():"查词不会修改背词记录",248,MUTED);
    }
}
static void status_line(void) {
    const char *s=voice_message_frames&&word_screen()?voice_status():!storage_ok?"未连接存储：进度仅本次有效":
        !storage_writable||!save_ok?"保存失败：主页查看存储说明":
        progress_dirty?"进度待保存：START 保存":"存储正常，进度已保存";
    /* Chinese status remains a fixed 16px grid. */
    clipped(bottom,8,175,s,248,MUTED);
}
static void draw(void) {
    char buf[128];
    rect(top,0,0,256,192,BG); rect(bottom,0,0,256,192,BG);
    text(top,14,8,"WORDDS 2.6",FG,1);draw_device_clock();
    if (screen==DICT_SEARCH||screen==DICT_DETAIL) { draw_dictionary();return; }
    if (screen==SETTINGS) {
        center(top,38,"学习设置",FG);
        center(top,66,deck_label,MUTED);
        center(top,96,mixed_review_enabled()?"穿插复习：开启":"穿插复习：关闭",FG);
        center(top,122,"开启后穿插之前答错的词",MUTED);
        center(top,146,"答对后不再穿插该词",MUTED);
        snprintf(buf,sizeof(buf),"A  穿插复习：%s",mixed_review_enabled()?"开启":"关闭");
        menu_button(20,buf,BLUE);menu_button(56,"X  重新开始本词库",RED);
        menu_button(92,"Y  存储说明",BLUE);menu_button(128,"B  返回主页",GREEN);
        status_line();return;
    }
    if (screen==RESET_CONFIRM) {
        center(top,48,"确定重新开始？",FG);
        center(top,80,deck_label,MUTED);
        center(top,112,"清除本轮学习记录",MUTED);
        center(top,140,"保留错词本与另一词库",MUTED);
        center(top,166,"今日统计不会清零",MUTED);
        center(bottom,36,"重新开始后从第一个词学习",FG);
        center(bottom,70,"穿插复习开关保持当前设置",MUTED);
        half_buttons("B  取消","A  确定");
        status_line();return;
    }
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
        draw_maker_credit();
        menu_button(20,"A  四级词汇",BLUE);menu_button(56,"X  六级词汇",GREEN);
        menu_button(92,"Y  离线英汉词典",BLUE);menu_button(128,"SELECT  存储说明",RED);
        status_line(); return;
    }
    snprintf(buf,sizeof(buf),"%s  %d词%s",deck_label,word_count,deck_is_complete()?"":"（示例）");
    text(top,14,32,buf,MUTED,1);
    if (screen==HOME) {
        int learned=count_studied();
        snprintf(buf,sizeof(buf),"已学 %d   未学 %d",learned,word_count-learned); center(top,76,buf,FG);
        snprintf(buf,sizeof(buf),"错词本 %d词",count_marked()); center(top,106,buf,FG);
        if (calendar_day_key()) snprintf(buf,sizeof(buf),"今日已练 %u词",count_practiced_today());
        else snprintf(buf,sizeof(buf),"请设置主机日期");
        center(top,134,buf,MUTED);
        center(top,156,"L / R 切换词库",MUTED);
        draw_maker_credit();
        menu_button(20,"A  开始 / 继续学习",BLUE);menu_button(56,"X  我的错词本",RED);
        menu_button(92,"Y  离线英汉词典",BLUE);menu_button(128,"SELECT  学习设置",GREEN);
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
        center(top,86,book_review?"本轮错词重练完成":"本轮词库已学完",FG);
        center(top,120,book_review?"错词会保留在错词本中":"在学习设置中可重新开始",MUTED); button(72,"B  返回主页",BLUE);
    } else {
        snprintf(buf,sizeof(buf),"%s  今日 %u词",screen==BOOK_CARD?"错词浏览":book_review?"错词重练":"学习",count_practiced_today());
        text(top,14,57,buf,MUTED,1);
        int word_end=draw_word(words[current].word);draw_phonetic(words[current].word,word_end+4);
        snprintf(buf,sizeof(buf),"记住 %u次  忘记 %u次",progress[current].correct,progress[current].wrong);
        center(top,151,buf,MUTED);
        center(top,173,progress[current].marked?"X 移出错词本":"X 加入错词本",MUTED);
        if (screen==BOOK_CARD||revealed) {
            int pages=meaning_pages(words[current].meaning,page,true);
            snprintf(buf,sizeof(buf),"释义 %d/%d  上下翻页",page+1,pages); text(bottom,14,5,buf,MUTED,1);
            if (screen==BOOK_CARD) half_buttons("L 上一个","R 下一个");
            else half_buttons("Y 不认识","A 认识");
        } else {
            center(bottom,30,"先回忆一下它的意思",MUTED); button(72,"A  查看释义",BLUE); center(bottom,148,"B 返回主页",MUTED);
        }
        voice_button();
    }
    status_line();
}
static void next_card(void) {
    if (book_review&&review_remaining<=0) current=-1;
    else current=select_next(current,book_review?1:0);
    revealed=false; page=0;
}
static void grade(bool remembered) {
    synchronize_device_clock();grade_word(current,remembered);
    if (book_review) --review_remaining;
    save_progress(); next_card();
}
static void open_help(void) { help_return=screen; screen=STORAGE; }
static int touch_action(int x,int y) {
    if (screen==DICT_SEARCH) return dictionary_touch(x,y);
    if (x<12||x>=244) return 0;
    if (word_screen()&&y>=120&&y<140) return KEY_SELECT;
    if (screen==SETTINGS) {
        if (y>=20&&y<48) return KEY_A;
        if (y>=56&&y<84) return KEY_X;
        if (y>=92&&y<120) return KEY_Y;
        if (y>=128&&y<156) return KEY_B;
        return 0;
    } else if (screen==RESET_CONFIRM&&y>=144&&y<168) {
        if (x<124) return KEY_B;
        if (x>=132) return KEY_A;
    }
    if (screen==CHOOSE||screen==HOME) {
        if (y>=20&&y<48) return KEY_A;
        if (y>=56&&y<84) return KEY_X;
        if (y>=92&&y<120) return KEY_Y;
        if (y>=128&&y<156) return KEY_SELECT;
    } else if (screen==DICT_DETAIL&&y>=144&&y<168) {
        if (x<124) return KEY_L;
        if (x>=132) return KEY_R;
    } else if (screen==STORAGE&&y>=104&&y<138) return KEY_A;
    else if (screen==BOOK) {
        if (!book_count&&y>=122&&y<156) return KEY_B;
        int row=(y-27)/19,first=(book_cursor/5)*5;
        if (book_count&&y>=27&&y<122&&first+row<book_count) { book_cursor=first+row; return 0; }
        if (book_count&&y>=144&&y<168) return x<124?KEY_A:x>=132?KEY_X:0;
    } else if ((screen==STUDY||screen==BOOK_CARD)&&current<0&&y>=72&&y<106) return KEY_B;
    else if (screen==STUDY&&!revealed&&y>=72&&y<106) return KEY_A;
    else if ((screen==BOOK_CARD||(screen==STUDY&&revealed))&&y>=144&&y<168) {
        if (x<124) return screen==BOOK_CARD?KEY_L:KEY_Y;
        if (x>=132) return screen==BOOK_CARD?KEY_R:KEY_A;
    }
    return 0;
}
int main(void) {
    videoSetMode(MODE_5_2D); videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG); vramSetBankC(VRAM_C_SUB_BG);
    int a=bgInit(3,BgType_Bmp16,BgSize_B16_256x256,0,0),b=bgInitSub(3,BgType_Bmp16,BgSize_B16_256x256,0,0);
    top=bgGetGfxPtr(a); bottom=bgGetGfxPtr(b); lcdMainOnTop();synchronize_device_clock();draw();
    storage_ok=fatInitDefault(); storage_writable=probe_storage();voice_init();draw();
    while (pmMainLoop()) {
        swiWaitForVBlank(); scanKeys();
        int k=keysDown()|(keysDownRepeat()&(KEY_UP|KEY_DOWN)); bool changed=k!=0;
        if (++clock_frames>=30) {
            clock_frames=0;uint32_t previous_day=calendar_day_key();
            if (synchronize_device_clock()) {
                if (previous_day!=calendar_day_key()) { changed=true;if (current_level&&storage_ok) save_progress(); }
                else draw_device_clock();
            }
        }
        if (voice_message_frames>0&&!--voice_message_frames) changed=true;
        if (keysDown()&KEY_TOUCH) { touchPosition t; touchRead(&t); k|=touch_action(t.px,t.py); changed=true; }
        if (k&KEY_START) { if (storage_ok) storage_writable=probe_storage(); save_progress(); }
        else if ((k&KEY_SELECT)&&word_screen()) {
            const DictEntry *entry=screen==DICT_DETAIL?dictionary_get(dictionary_first+dictionary_cursor):NULL;
            voice_play(entry?entry->word:words[current].word);voice_message_frames=240;
        }
        else if (screen==SETTINGS) {
            if (k&KEY_B) screen=HOME;
            else if (k&KEY_A) { set_mixed_review(!mixed_review_enabled());save_progress(); }
            else if (k&KEY_X) screen=RESET_CONFIRM;
            else if (k&KEY_Y) open_help();
        } else if (screen==RESET_CONFIRM) {
            if (k&KEY_B) screen=SETTINGS;
            else if (k&KEY_A) {
                reset_current_deck();current=-1;book_review=false;review_remaining=0;
                revealed=false;page=0;rebuild_book();screen=HOME;
            }
        }
        else if (screen==DICT_SEARCH) {
            if (k&KEY_B) screen=dictionary_return;
            else if (k&KEY_X) {
                size_t n=strlen(dictionary_query);if (n) { dictionary_query[n-1]=0;dictionary_refresh(); }
            } else if (k&KEY_Y) { dictionary_query[0]=0;dictionary_refresh(); }
            else if (dictionary_hits) {
                if (k&KEY_UP) dictionary_cursor=(dictionary_cursor+dictionary_hits-1)%dictionary_hits;
                else if (k&KEY_DOWN) dictionary_cursor=(dictionary_cursor+1)%dictionary_hits;
                else if (k&KEY_L) { dictionary_cursor-=5;if (dictionary_cursor<0) dictionary_cursor=0; }
                else if (k&KEY_R) { dictionary_cursor+=5;if (dictionary_cursor>=dictionary_hits) dictionary_cursor=dictionary_hits-1; }
                else if (k&KEY_A) { dictionary_page=0;screen=DICT_DETAIL; }
            }
        } else if (screen==DICT_DETAIL) {
            const DictEntry *entry=dictionary_get(dictionary_first+dictionary_cursor);
            if (k&KEY_B) screen=DICT_SEARCH;
            else if (entry) {
                if (k&(KEY_L|KEY_R)) {
                    dictionary_cursor=(dictionary_cursor+dictionary_hits+(k&KEY_L?-1:1))%dictionary_hits;dictionary_page=0;
                } else if (k&(KEY_UP|KEY_DOWN)) {
                    int pages=meaning_pages(entry->meaning,dictionary_page,false);
                    dictionary_page=(dictionary_page+pages+(k&KEY_UP?-1:1))%pages;
                }
            }
        } else if (screen==STORAGE) {
            if (k&KEY_B) screen=help_return;
            else if (k&KEY_A) {
                if (!storage_ok) storage_ok=fatInitDefault();
                storage_writable=probe_storage(); if (current_level) save_progress();
            }
        } else if (screen==CHOOSE) {
            if (k&KEY_SELECT) open_help();
            else if (k&KEY_Y) dictionary_open();
            else if (k&(KEY_A|KEY_X)) {
                center(bottom,158,"正在读取进度…",MUTED);
                if (activate_deck(k&KEY_X?6:4)) {
                    screen=HOME;
                    if (storage_ok) { storage_writable=probe_storage(); save_progress(); }
                }
            }
        } else if (screen==HOME) {
            if (k&(KEY_L|KEY_R|KEY_B)) { save_progress(); screen=CHOOSE; }
            else if (k&KEY_SELECT) screen=SETTINGS;
            else if (k&KEY_Y) dictionary_open();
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
