/* Regression for a voice closing after its batch slot has been reused.
 * From the CLANG64 shell with the probe built, run
 * clang -std=c11 -O2 -I. -Isrc tests/test_ajm_reuse.c out/gpu/libatrac9.a -lavcodec -lavutil -lpthread -o out/ajm-reuse.exe
 */
#undef NDEBUG
#include "runtime_ajm.c"
#include <assert.h>
uintptr_t runtime_lookup(const RuntimeExport *table, size_t count, const char *nid) {
    (void)table; (void)count; (void)nid;
    return 0;
}

int main(void) {
    unsigned ctx, other, stale, curr, t[MAX_BATCHES];
    unsigned char buf[8]={0};
    assert(!ajm_initialize(0,&ctx));
    assert(!ajm_initialize(0,&other));
    assert(!ajm_batch_start(ctx,buf,0,0,NULL,&stale));
    assert(!ajm_batch_wait(ctx,stale,0,NULL));
    for(int i=0;i<20000;++i) {
        assert(!ajm_batch_start(ctx,buf,0,0,NULL,&curr));
        assert(ajm_batch_wait(ctx,stale,16,NULL)==ERR_INVALID_BATCH);
        assert(ajm_batch_wait(other,curr,0,NULL)==ERR_INVALID_BATCH);
        assert(!ajm_batch_wait(ctx,curr,0,NULL));
        stale=curr;
    }
    for(int i=0;i<MAX_BATCHES;++i) assert(!ajm_batch_start(ctx,buf,0,0,NULL,&t[i]));
    assert(ajm_batch_start(ctx,buf,0,0,NULL,&curr)==ERR_OUT_OF_RESOURCES);
    assert(!ajm_finalize(ctx));
    assert(!ajm_initialize(0,&ctx));
    for(int i=0;i<MAX_BATCHES;++i) {
        assert(!ajm_batch_start(ctx,buf,0,0,NULL,&curr));
        assert(ajm_batch_wait(ctx,t[i],0,NULL)==ERR_INVALID_BATCH);
    }
    assert(!ajm_finalize(ctx));assert(!ajm_finalize(other));
    puts("Passed 20k stale waits, ownership, capacity and context reuse");
}
