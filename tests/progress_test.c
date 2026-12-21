/* SPDX-License-Identifier: BSD-2-Clause */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "../boot/xnuloader/XnuLoader/Progress.h"
int main(void) {
    const size_t width=1440,height=3040,stride=width*4,size=height*stride;
    unsigned char *p=malloc(size+8192); assert(p); memset(p,0x5a,size+8192);
    struct b2l_handoff_info info={0};
    B2lProgressPrepare((uintptr_t)p+4096,stride,width,height,&info);
    assert(info.panel_base==(uintptr_t)p+4096+(height/3)*stride+((width-1184)/2)*4);
    for(size_t i=0;i<6;++i) {
        B2lProgressSet(&info,i,0x00ff00);
        for(size_t y=0;y<64;++y)for(size_t x=0;x<128;++x) {
            uint32_t pixel; memcpy(&pixel,(void *)(uintptr_t)(info.panel_base+(i*96+y)*stride+x*4),4);
            assert(pixel==0x00ff00);
        }
    }
    for(size_t i=0;i<4096;++i) assert(p[i]==0x5a && p[4096+size+i]==0x5a);
    B2lProgressPrepare((uintptr_t)p+4096,stride,500,100,&info);
    assert(!info.panel_base); B2lProgressSet(&info,0,0x00ff00);
    free(p);
    /* S10e GOP 1080 x 2280: the panel spans the full width instead of being rejected. */
    {
        const size_t w=1080,h=2280,s=w*4,n=h*s;
        unsigned char *q=malloc(n+8192); assert(q); memset(q,0x5a,n+8192);
        struct b2l_handoff_info c={0};
        B2lProgressPrepare((uintptr_t)q+4096,s,w,h,&c);
        assert(c.panel_base==(uintptr_t)q+4096+(h/3)*s);
        for(size_t i=0;i<6;++i) {
            B2lProgressSet(&c,i,0x00ff00);
            for(size_t y=0;y<64;++y)for(size_t x=0;x<128;++x) {
                uint32_t pixel; memcpy(&pixel,(void *)(uintptr_t)(c.panel_base+(i*96+y)*s+x*4),4);
                assert(pixel==0x00ff00);
            }
        }
        for(size_t i=0;i<4096;++i) assert(q[i]==0x5a && q[4096+n+i]==0x5a);
        B2lProgressPrepare((uintptr_t)q+4096,s,719,h,&c);
        assert(!c.panel_base);
        free(q);
    }
    puts("Direct framebuffer progress bounds and stage tests passed");
}
