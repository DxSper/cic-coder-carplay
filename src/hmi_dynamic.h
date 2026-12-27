#ifndef HMI_DYNAMIC_H
#define HMI_DYNAMIC_H
#include "hmi_profiles.h"
#include <string.h>

/* Loaded SH4 ELF32, not a file: dynamic pointers are virtual addresses.
 * The reader must reject requests outside ordinary readable mappings. */
typedef int (*hmi_read_fn)(unsigned,void *,unsigned);
struct hmi_tables { unsigned hash, names, symbols, bytes, buckets, count; };

static unsigned hmi_symbol(hmi_read_fn get,const struct hmi_tables *t,const char *name){
    unsigned h=0,i,ix,found=0;
    for(i=0;name[i];i++){
        unsigned high;
        h=(h<<4)+(unsigned char)name[i];
        high=h&0xf0000000U;
        h=(h^(high>>24))&~high;
    }
    if(get(t->hash+8+4*(h%t->buckets),&ix,4)) return 0;
    for(i=0;ix && i<64;i++){
        unsigned sym[4],len=(unsigned)strlen(name)+1;
        char text[64];
        if(ix>=t->count || get(t->symbols+16*ix,sym,sizeof sym) ||
           sym[0]>=t->bytes || len>sizeof text) return 0;
        if(len<=t->bytes-sym[0]){
            if(get(t->names+sym[0],text,len)) return 0;
            if(!memcmp(text,name,len)){
                unsigned vt[3];
                /* Only the measured 17-word CCS interface; no generic
                 * suffix match, imports, duplicate definitions or aliases. */
                if(found || !sym[1] || (sym[1]&3) || sym[2]!=68 ||
                   !(sym[3]>>16) || (sym[3]&15)!=1 ||
                   get(sym[1],vt,sizeof vt) || vt[0] || !vt[2]) return 0;
                found=sym[1];
            }
        }
        if(get(t->hash+8+4*(t->buckets+ix),&ix,4)) return 0;
    }
    return ix?0:found;
}

static int hmi_resolve(hmi_read_fn get,unsigned base,struct hmi_profile *out){
    unsigned hdr[13],ph[8],dyn=0,size=0,i,pair[2],counts[2],rot,push;
    struct hmi_tables t={0};
    if(base>0xfffe0000U || get(base,hdr,sizeof hdr) || hdr[0]!=0x464c457f ||
       (hdr[1]&0xffffff)!=0x010101 || hdr[4]!=0x002a0002 ||
       hdr[7]>65536 || hdr[10]!=0x00200034 || (hdr[11]&65535)>64) return 0;
    for(i=0;i<(hdr[11]&65535);i++){
        if(get(base+hdr[7]+32*i,ph,sizeof ph)) return 0;
        if(ph[0]==2){
            if(dyn) return 0;
            dyn=ph[2]; size=ph[4];
        }
    }
    if(!dyn || size>4096 || dyn>0xffffffffU-size) return 0;
    for(i=0;i+8<=size;i+=8){
        if(get(dyn+i,pair,8)) return 0;
        if(!pair[0]) break;
        switch(pair[0]){
        case 4: t.hash=pair[1]; break;
        case 5: t.names=pair[1]; break;
        case 6: t.symbols=pair[1]; break;
        case 10: t.bytes=pair[1]; break;
        case 11: if(pair[1]!=16) return 0; break;
        }
    }
    if(i+8>size || !t.hash || !t.names || !t.symbols || !t.bytes ||
       t.bytes>0xffffffffU-t.names || get(t.hash,counts,8)) return 0;
    t.buckets=counts[0]; t.count=counts[1];
    if(!t.buckets || !t.count || t.buckets>262144 || t.count>262144 ||
       t.hash>0xffffffffU-8-4*(t.buckets+t.count) ||
       t.symbols>0xffffffffU-16*t.count) return 0;
    rot=hmi_symbol(get,&t,"_ZTVN24CPxyCentralControlSystem17CccsRotaryEncoderE");
    push=hmi_symbol(get,&t,"_ZTVN24CPxyCentralControlSystem14CccsPushButtonE");
    if(!rot || !push || rot==push) return 0;
    *out=HMI_PROFILES[0]; /* CCS member layout, not a firmware identity */
    out->tag="dynamic-ccs"; out->vt_rotary=rot; out->vt_push=push;
    return 1;
}
#endif
