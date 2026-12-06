#include <nds.h>
#include <filesystem.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "model.h"
#include "voice.h"
static unsigned char sample[262144] __attribute__((aligned(32)));
static int channel=-1;
static bool voice_fs_ready;
static const char *last_status="SELECT 播放英式发音";
static uint32_t voice_read_le32(const unsigned char *p) {
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
void voice_init(void) {
    soundEnable();
    /* Some NitroFS implementations change the default device/directory.
       Restore it so existing absolute FAT save paths keep referring to FAT. */
    char previous_directory[512];
    bool restore=getcwd(previous_directory,sizeof(previous_directory))!=NULL;
    voice_fs_ready=nitroFSInit(NULL);
    if (restore) chdir(previous_directory);
}
const char *voice_status(void) { return last_status; }
bool voice_play(const char *word) {
    const DictEntry *entry=dictionary_exact(word);
    if (!entry||!entry->audio_size||!voice_pack_count) { last_status="音标语音尚未生成";return false; }
    if (!voice_fs_ready) { last_status="内置语音挂载失败";return false; }
    if (entry->audio_size>sizeof(sample)||entry->audio_size%4||entry->audio_offset<32) {
        last_status="语音索引无效";return false;
    }
    FILE *f=fopen("nitro:/voice-uk.pak","rb");
    if (!f) { last_status="内置语音读取失败";return false; }
    unsigned char head[32];
    bool valid=fread(head,1,32,f)==32&&!memcmp(head,"WDSVUK2",8)&&voice_read_le32(head+8)==22050&&
        voice_read_le32(head+12)==voice_pack_count&&!memcmp(head+16,voice_pack_signature,16);
    if (!valid) { fclose(f);last_status="语音包版本不匹配";return false; }
    if (channel>=0) { soundKill(channel);channel=-1;swiWaitForVBlank(); }
    bool ok=fseek(f,(long)entry->audio_offset,SEEK_SET)==0&&fread(sample,1,entry->audio_size,f)==entry->audio_size;
    fclose(f);
    if (!ok) { last_status="语音包读取失败";return false; }
    DC_FlushRange(sample,entry->audio_size);
    channel=soundPlaySample(sample,SoundFormat_16Bit,entry->audio_size,22050,127,64,false,0);
    last_status=channel>=0?"正在播放英式自然语音":"播放失败，请检查音量";
    return channel>=0;
}
