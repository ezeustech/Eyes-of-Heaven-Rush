#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include "../src/rush_anime.h"
int main(int argc,char **argv){
    unsigned char mock[40]="RUSHAT01", buffer[32];
    uint32_t r[3]={1,2050,4};
    memcpy(mock+8,r,12);
    memcpy(mock+20,"ABCD",4);
    r[1]=2055;
    memcpy(mock+24,r,12);
    memcpy(mock+36,"EFGH",4);
    memset(buffer,'-',sizeof buffer);
    overlay_anime(1,buffer,2048,12);
    assert(!memcmp(buffer,"------------",12));
    assert(!anime_parse(mock,sizeof mock-1));
    assert(!anime_count && anime_parse(mock,sizeof mock));
    overlay_anime(3,buffer,2048,12);
    assert(!memcmp(buffer,"------------",12));
    overlay_anime(1,buffer,2048,12);
    assert(!memcmp(buffer,"--ABCD-EFGH-",12));
    overlay_anime(1,buffer,2052,5);
    assert(!memcmp(buffer,"CDAEF",5));
    anime_count=0;
    r[1]=2052;
    memcpy(mock+24,r,12);
    assert(!anime_parse(mock,sizeof mock));
    if(argc==2){
        load_anime(argv[1]);
        assert(anime_count==161);
        for(unsigned i=0;i<anime_count;i++){
            const RushAnime *a=anime_index+i;
            assert(a->region==3); /* Leave both native body archives untouched. */
            unsigned char *sample=malloc(a->length+2);
            assert(sample);
            sample[0]=sample[a->length+1]=42;
            overlay_anime(a->region,sample,a->offset-1,a->length+2);
            assert(!memcmp(sample+1,a->pixels,a->length));
            assert(sample[0]==42 && sample[a->length+1]==42);
            free(sample);
        }
    }
    puts("Anime cache boundary, overlap and range tests passed.");
}
