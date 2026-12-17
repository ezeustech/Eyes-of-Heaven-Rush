#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <assert.h>
#include "../src/rush_english.h"
#include "../src/rush_anime.h"

int main(int argc,char **argv){
    assert(argc==3);
    load_english(argv[1]);
    load_anime(argv[2]);
    assert(english_count==273 && anime_count==161);
    int chapter=0;
    for(unsigned i=0;i<english_count;i++){
        const RushEnglishRange *patch=&english_ranges[i];
        chapter+=patch->region==1 && patch->offset==2358167300u && patch->length==1048576;
        for(unsigned j=0;j<anime_count;j++){
            const RushAnime *texture=&anime_index[j];
            assert(texture->region!=patch->region ||
                   texture->offset+texture->length<=patch->offset ||
                   texture->offset>=patch->offset+patch->length);
        }
        unsigned char *out=calloc(1,patch->length);
        for(unsigned at=0;at<patch->length;){
            unsigned n=patch->length-at;
            if(n>65521)n=65521;
            overlay_anime(patch->region,out+at,patch->offset+at,n);
            overlay_english(patch->region,out+at,patch->offset+at,n);
            at+=n;
        }
        assert(!memcmp(out,patch->bytes,patch->length));
        free(out);
    }
    assert(chapter==1);
    puts("All restored UI ranges including stage chapters read correctly with Anime enabled");
}
