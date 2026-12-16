#pragma once
/* Read-only texture patches. The CPK table, model data, moves and saves
 * all come from the regular installation. Load this cache only on opt-in. */
typedef struct {
    unsigned region,offset,length;
    const unsigned char *pixels;
} RushAnime;
static RushAnime anime_index[1024];
static unsigned anime_count;
static int anime_parse(const unsigned char *data,size_t size){
    static const unsigned limit[]={0,2839002912u,1341546560u,3114292848u};
    if(size<8 || memcmp(data,"RUSHAT01",8))return 0;
    size_t i=8;
    unsigned total=0,previous=0,end=0;
    while(i<size){
        uint32_t fields[3];
        if(size-i<sizeof fields || total>=1024)return 0;
        memcpy(fields,data+i,sizeof fields);i+=sizeof fields;
        unsigned k=fields[0],a=fields[1],n=fields[2];
        if(!k || k>3 || !n || n>16*1024*1024 || n>size-i ||
           a<2048 || a>limit[k]-n || k<previous || (k==previous && a<end))return 0;
        anime_index[total++]=(RushAnime){k,a,n,data+i};
        i+=n;previous=k;end=a+n;
    }
    anime_count=total;
    return total!=0;
}
static void load_anime(const char *path){
#ifdef _WIN32
    if(!path || !*path || anime_count)return;
    HANDLE f=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE){puts("Rush: anime cache unavailable");return;}
    LARGE_INTEGER size;
    HANDLE section=NULL;
    if(GetFileSizeEx(f,&size) && size.QuadPart>=8 && size.QuadPart<=768LL*1024*1024)
        section=CreateFileMappingA(f,NULL,PAGE_READONLY,0,0,NULL);
    CloseHandle(f);
    if(!section)return;
    const unsigned char *data=MapViewOfFile(section,FILE_MAP_READ,0,0,0);
    CloseHandle(section);
    if(!data)return;
    if(!anime_parse(data,(size_t)size.QuadPart)){
        UnmapViewOfFile(data);puts("Rush: invalid anime cache");return;
    }
    printf("Rush: %u anime texture ranges ready\n",anime_count);
#else
    (void)path;
#endif
}
static void overlay_anime(unsigned region,void *buffer,int64_t start,int64_t size){
    if(!anime_count || !region || start<0 || size<=0 || start>INT64_MAX-size)return;
    unsigned lo=0,hi=anime_count;
    while(lo<hi){
        unsigned m=(hi+lo)/2;
        const RushAnime *r=anime_index+m;
        if(r->region<region || (r->region==region && r->offset+r->length<=start))lo=m+1;
        else hi=m;
    }
    for(;lo<anime_count;lo++){
        const RushAnime *r=anime_index+lo;
        if(r->region!=region || r->offset>=start+size)break;
        int64_t a=start>r->offset?start:r->offset,end=(int64_t)r->offset+r->length;
        int64_t b=end<start+size?end:start+size;
        if(b>a){
            memcpy((char*)buffer+(a-start),r->pixels+(a-r->offset),(size_t)(b-a));
            if(a==r->offset && getenv("BB_ODYSSEY_COOP_TRACE"))
                printf("Anime range %u at %u (%u bytes)\n",region,r->offset,r->length);
        }
    }
}
