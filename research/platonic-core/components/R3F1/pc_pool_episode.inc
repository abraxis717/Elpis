static int f1_episode(cgp_pool *pool,const cgp_handle *h,const p_core *c,const gd_index *g,const r_registry *r,
                     uint32_t src,uint32_t dst,uint32_t witness,uint32_t code,uint64_t expected,
                     uint64_t obs,const double *x,const double *y,const uint8_t digest[32],unsigned fault,e_report *report){
    if(!pool||!h||!digest||!x||!y||!report||!obs||fault>11||fegetround()!=FE_TONEAREST)return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_INPUTS;i++)if(!isfinite(x[i])||(i%CGR_INPUTS==CGR_INPUTS-1&&x[i]!=1.))return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_OUTPUTS;i++)if(!isfinite(y[i]))return A_BAD;
    cgr_info info;
    if(cgp_inspect(pool,h,&info)!=CGR_OK||info.active)return A_BAD;
    if(info.revision!=expected||obs<=info.observation)return E_STALE;
    uint8_t actual[32];if(ct_support_digest(x,y,actual)||memcmp(actual,digest,32))return F1_DIGEST;
    a_anchor a;int rc=f1_binding(c,g,r,src,dst,witness,code,h,&a);if(rc)return rc;
    e_report z={.b={.min_margin=INFINITY}};double m,slow[CGR_PARAMS],fast[CGR_PARAMS];
    if(f1_gate(pool,h,CGR_SLOW,&a,&m)!=PC_OK)return A_DENIED;
    z.b.min_margin=m;if(f1_gate(pool,h,CGR_FAST,&a,&m)!=PC_OK)return A_DENIED;
    z.b.min_margin=fmin(z.b.min_margin,m);
    if(cgp_copy_bank(pool,h,CGR_SLOW,slow)!=CGR_OK)return A_NATIVE;
    double start=b_loss(slow,x,y);if(!isfinite(start))return A_NATIVE;
    if(cgp_begin(pool,h)!=CGR_OK)return A_NATIVE;
#define E_NATIVE(expr) do{if((expr)!=CGR_OK){rc=A_NATIVE;goto abort;}}while(0)
#define E_GATE(bank) do{rc=f1_gate(pool,h,bank,&a,&m);if(rc)goto abort;z.b.min_margin=fmin(z.b.min_margin,m);}while(0)
#define E_INJECT(n) do{if(fault==(n)){rc=E_FAULT;goto abort;}}while(0)
    E_NATIVE(cgp_observe(pool,h,obs,x,y));
    for(unsigned t=0;t<CGR_STEPS;t++){
        double p[CGR_PARAMS],dir[CGR_PARAMS],corrected[CGR_PARAMS];
        E_NATIVE(cgp_copy_bank(pool,h,CGR_STAGED_FAST,fast));
        double loss=b_loss(fast,x,y);if(!isfinite(loss)){rc=A_NATIVE;goto abort;}
        E_NATIVE(cgp_propose_update(pool,h));E_NATIVE(cgp_copy_bank(pool,h,CGR_PROPOSAL,p));
        z.b.trials++;c_trials++;
        int full=0;
        if(b_eval(p,&a,&m)&&m>=B_MARGIN){double l=b_loss(p,x,y);full=isfinite(l)&&l<loss-B_EPS;}
        if(full)z.b.full++;
        else{
            if(d_endpoint(fast,p,&a,x,y,loss,corrected,&z.b,&z.d)){z.b.projected++;z.d.endpoint++;}
            else{
                z.d.fallback++;for(unsigned i=0;i<CGR_PARAMS;i++)dir[i]=p[i]-fast[i];
                double scale[CGR_PARAMS],proj[CGR_PARAMS];
                int ok1=b_candidate(fast,dir,&a,x,y,loss,scale,&z.b),ok2=0;
                z.d.jac++;if(b_direction(fast,&a,dir))ok2=b_candidate(fast,dir,&a,x,y,loss,proj,&z.b);
                if(ok2&&(!ok1||b_loss(proj,x,y)<b_loss(scale,x,y))){memcpy(corrected,proj,sizeof corrected);z.b.projected++;}
                else if(ok1){memcpy(corrected,scale,sizeof corrected);z.b.scaled++;}
                else{z.b.stalled++;rc=A_DENIED;goto abort;}
            }
            rc=f1_replace(pool,h,expected,obs,t,p,corrected,&a,x,y);if(rc)goto abort;
        }
        E_GATE(CGR_PROPOSAL);E_NATIVE(cgp_learn(pool,h));E_GATE(CGR_STAGED_FAST);
        z.accepted++;E_INJECT(t+1u);
    }
    E_NATIVE(cgp_consolidate(pool,h));E_GATE(CGR_STAGED_SLOW);E_INJECT(9);
    E_NATIVE(cgp_copy_bank(pool,h,CGR_STAGED_SLOW,slow));
    double end=b_loss(slow,x,y);if(!isfinite(end)||!(end<start-B_EPS)){rc=A_DENIED;goto abort;}
    E_NATIVE(cgp_reset_fast(pool,h));E_GATE(CGR_STAGED_FAST);E_INJECT(10);
    /* Revalidate exact witness at publication boundary. Exclusive ownership is
       required; this is not concurrency or authenticated evidence handling. */
    a_anchor again;rc=f1_binding(c,g,r,src,dst,witness,code,h,&again);if(rc)goto abort;
    if(a.n!=again.n||memcmp(a.x,again.x,sizeof a.x)||memcmp(a.label,again.label,sizeof a.label)){rc=E_STALE;goto abort;}
    E_INJECT(11);
    E_NATIVE(cgp_commit(pool,h));*report=z;return PC_OK;
abort:
    if(cgp_abort(pool,h)!=CGR_OK)rc=A_NATIVE;
    return rc; /* report remains unchanged on refusal */
#undef E_NATIVE
#undef E_GATE
#undef E_INJECT
}
