#include "model.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef WORDDS_DATA_DIR
#define WORDDS_DATA_DIR "/wordds"
#endif
#define DAILY_BYTES ((MAX_WORDS+7)/8)
static unsigned char daily_bits[2][DAILY_BYTES];
static uint32_t daily_dates[2], daily_sequences[2], current_calendar_day;
static bool daily_loaded[2], daily_dirty[2];
static int daily_slots[2]={-1,-1};
static int daily_deck(void) { return current_level==4?0:1; }
static bool daily_valid_date(uint32_t value) {
    unsigned year=value/10000,month=value/100%100,day=value%100;
    static const unsigned days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    if (year<1970||year>2199||month<1||month>12||day<1) return false;
    unsigned last=days[month-1];
    if (month==2&&year%4==0&&(year%100!=0||year%400==0)) ++last;
    return day<=last;
}
void set_calendar_day(uint32_t value) { current_calendar_day=daily_valid_date(value)?value:0; }
uint32_t calendar_day_key(void) { return current_calendar_day; }
static uint32_t daily_read32(const unsigned char *p) {
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static void daily_write32(unsigned char *p,uint32_t value) {
    for (int i=0;i<4;++i) p[i]=(value>>(8*i))&255;
}
static uint32_t daily_checksum(const unsigned char *p,size_t length) {
    uint32_t hash=2166136261u;while (length--) { hash^=*p++;hash*=16777619u; }return hash;
}
static void daily_path(char *path,size_t size,int slot) {
    snprintf(path,size,WORDDS_DATA_DIR "/cet%d-daily-%d.dat",current_level,slot);
}
static unsigned char *daily_read_file(const char *path,uint32_t *sequence,uint32_t *date,unsigned *count) {
    FILE *f=fopen(path,"rb");if (!f) return NULL;
    unsigned char head[24];
    if (fread(head,1,24,f)!=24||memcmp(head,"WDT1",4)) { fclose(f);return NULL; }
    uint32_t serial=daily_read32(head+4),day=daily_read32(head+8);unsigned n=daily_read32(head+12);
    uint32_t guard=serial^day^n^0x57445431u^((uint32_t)current_level<<24);
    if (!daily_valid_date(day)||n>MAX_WORDS||daily_read32(head+20)!=guard) { fclose(f);return NULL; }
    unsigned char *data=malloc((size_t)n*4+1);if (!data) { fclose(f);return NULL; }
    bool ok=fread(data,4,n,f)==n&&fgetc(f)==EOF&&daily_checksum(data,(size_t)n*4)==daily_read32(head+16);
    fclose(f);
    if (!ok) { free(data);return NULL; }
    *sequence=serial;*date=day;*count=n;return data;
}
void load_daily_progress(void) {
    if (!current_level||!storage_ok) return;
    int d=daily_deck();if (daily_loaded[d]) return;
    uint32_t seq[2]={0},dates[2]={0};unsigned counts[2]={0};unsigned char *data[2]={NULL,NULL};char path[192];
    for (int slot=0;slot<2;++slot) { daily_path(path,sizeof(path),slot);data[slot]=daily_read_file(path,&seq[slot],&dates[slot],&counts[slot]); }
    int chosen=data[0]?0:-1;
    if (data[1]&&(chosen<0||(int32_t)(seq[1]-seq[0])>0)) chosen=1;
    if (chosen>=0) {
        daily_sequences[d]=seq[chosen];daily_slots[d]=chosen;
        /* Preserve words already answered in RAM before storage became available. */
        if (!daily_dates[d]) daily_dates[d]=dates[chosen];
        if (daily_dates[d]==dates[chosen]) for (unsigned n=0;n<counts[chosen];++n) {
            int i=index_for_word_id(daily_read32(data[chosen]+n*4));
            if (i>=0) daily_bits[d][i/8]|=(unsigned char)(1u<<(i&7));
        }
    }
    free(data[0]);free(data[1]);daily_loaded[d]=true;
}
static bool daily_ensure_today(void) {
    if (!current_level||!current_calendar_day) return false;
    load_daily_progress();int d=daily_deck();
    if (daily_dates[d]!=current_calendar_day) {
        daily_dates[d]=current_calendar_day;memset(daily_bits[d],0,DAILY_BYTES);
        daily_dirty[d]=true;progress_dirty=true;
    }
    return true;
}
unsigned count_practiced_today(void) {
    if (!daily_ensure_today()) return 0;
    int d=daily_deck();unsigned count=0;
    for (int i=0;i<word_count;++i) if (daily_bits[d][i/8]&(1u<<(i&7))) ++count;
    return count;
}
void record_daily_word(int i) {
    if (i<0||i>=word_count||!daily_ensure_today()) return;
    int d=daily_deck();unsigned char mask=(unsigned char)(1u<<(i&7));
    if (!(daily_bits[d][i/8]&mask)) { daily_bits[d][i/8]|=mask;daily_dirty[d]=true;progress_dirty=true; }
}
bool daily_progress_dirty(void) { return current_level&&daily_dirty[daily_deck()]; }
bool save_daily_progress(void) {
    if (!current_level||!current_calendar_day) return true;
    daily_ensure_today();int d=daily_deck();if (!daily_dirty[d]) return true;
    if (!storage_ok) return false;
    unsigned count=count_practiced_today();size_t length=(size_t)count*4;
    unsigned char *data=malloc(length?length:1);if (!data) return false;
    unsigned n=0;
    for (int i=0;i<word_count;++i) if (daily_bits[d][i/8]&(1u<<(i&7))) { daily_write32(data+n*4,words[i].id);++n; }
    uint32_t seq=daily_sequences[d]+1;unsigned char head[24];memcpy(head,"WDT1",4);
    daily_write32(head+4,seq);daily_write32(head+8,daily_dates[d]);daily_write32(head+12,count);
    daily_write32(head+16,daily_checksum(data,length));
    daily_write32(head+20,seq^daily_dates[d]^count^0x57445431u^((uint32_t)current_level<<24));
    mkdir(WORDDS_DATA_DIR,0777);int slot=daily_slots[d]==0?1:0;char path[192];daily_path(path,sizeof(path),slot);
    FILE *f=fopen(path,"wb");bool ok=false;
    if (f) {
        ok=fwrite(head,1,24,f)==24&&fwrite(data,1,length,f)==length;
        if (fflush(f)) ok=false;
        if (fclose(f)) ok=false;
    }
    free(data);
    if (ok) { daily_sequences[d]=seq;daily_slots[d]=slot;daily_dirty[d]=false; }
    return ok;
}
