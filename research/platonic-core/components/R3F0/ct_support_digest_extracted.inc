_Static_assert(sizeof(double)==8 && DBL_MANT_DIG==53 && DBL_MAX_EXP==1024 && FLT_RADIX==2,"binary64 required");
int ct_support_digest(const double *x,const double *y,uint8_t out[32]){
    if(!x||!y||!out)return CT_INVALID;
    for(unsigned i=0;i<CGR_SUPPORT;i++)if(x[i*CGR_INPUTS+4]!=1.0)return CT_INVALID;
    static const char domain[]="elpis.cgc.r97w.support.v1";
    elpis_sha256_ctx h;elpis_sha256_init(&h);elpis_sha256_update(&h,domain,sizeof domain-1);
    for(unsigned b=0;b<2;b++){
        const double *p=b?y:x;unsigned n=CGR_SUPPORT*(b?CGR_OUTPUTS:CGR_INPUTS);
        for(unsigned i=0;i<n;i++){
            if(!isfinite(p[i]))return CGR_NONFINITE;
            uint64_t bits;uint8_t le[8];memcpy(&bits,p+i,8);
            for(unsigned j=0;j<8;j++)le[j]=(uint8_t)(bits>>(8*j));
            elpis_sha256_update(&h,le,8);
        }
    }
    uint8_t digest[32];elpis_sha256_final(&h,digest);memcpy(out,digest,32);return 0;
}
