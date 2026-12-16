#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Runtime-only replacement ranges, generated from the selected local game.
// No writes to the game folder, including installations using hard links.
typedef struct {
    unsigned region;
    uint32_t offset, length;
    unsigned char *bytes;
} RushEnglishRange;
static RushEnglishRange english_ranges[320];
static unsigned english_count;

static void load_english(const char *path) {
    if (!path || !*path || english_count) return;
    FILE *f=fopen(path,"rb");
    if (!f) return;
    char magic[8];
    unsigned count=0,total=0;
    if (fread(magic,1,8,f)!=8 || memcmp(magic,"RUSHEN01",8)) goto invalid;
    for (;;) {
        uint32_t header[3];
        size_t n=fread(header,1,sizeof header,f);
        if (!n && feof(f)) break;
        if (n!=sizeof header || count>=320) goto invalid;
        uint32_t region=header[0],offset=header[1],length=header[2];
        if (region>1 || !length || length>4*1024*1024 || (total+=length)>64*1024*1024 ||
            (uint64_t)offset+length>(region?1341546560ULL:2839002912ULL)) goto invalid;
        unsigned char *bytes=malloc(length);
        if (!bytes) goto invalid;
        english_ranges[count++]=(RushEnglishRange){region+1,offset,length,bytes};
        if (fread(bytes,1,length,f)!=length) goto invalid;
    }
    fclose(f);
    english_count=count;
    if (count) printf("Rush: %u English replacement ranges ready\n",count);
    return;
invalid:
    while (count) free(english_ranges[--count].bytes);
    fclose(f);
    puts("Rush: skipping incomplete English cache");
}

static void overlay_english(unsigned region,void *buffer,int64_t start,int64_t size) {
    if (!region || start<0 || size<=0 || start>INT64_MAX-size) return;
    for (unsigned i=0;i<english_count;++i) {
        const RushEnglishRange *r=&english_ranges[i];
        if (region!=r->region) continue;
        int64_t first=start>r->offset?start:r->offset, end=(int64_t)r->offset+r->length;
        int64_t last=start+size<end?start+size:end;
        if (last>first) memcpy((unsigned char*)buffer+(first-start),r->bytes+(first-r->offset),(size_t)(last-first));
    }
}
