static int f_episode(cgr_cell *cell,const p_core *c,const gd_index *g,const r_registry *r,
                     uint32_t src,uint32_t dst,uint32_t witness,uint64_t expected,
                     uint64_t obs,const double *x,const double *y,unsigned fault,e_report *report){
    if(!cell||!x||!y||!report||!obs||fault>11||fegetround()!=FE_TONEAREST)return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_INPUTS;i++)if(!isfinite(x[i])||(i%CGR_INPUTS==CGR_INPUTS-1&&x[i]!=1.))return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_OUTPUTS;i++)if(!isfinite(y[i]))return A_BAD;
    cgr_info info;
    if(cgr_inspect(cell,&info)!=CGR_OK||info.active)return A_BAD;
    if(info.revision!=expected||obs<=info.observation)return E_STALE;
    a_anchor a;int rc=f_derive(c,g,r,src,dst,witness,&a);if(rc)return rc;
    e_report z={.b={.min_margin=INFINITY}};double m,slow[CGR_PARAMS],fast[CGR_PARAMS];
    if(a_gate(cell,CGR_SLOW,&a,&m)!=PC_OK)return A_DENIED;
    z.b.min_margin=m;if(a_gate(cell,CGR_FAST,&a,&m)!=PC_OK)return A_DENIED;
    z.b.min_margin=fmin(z.b.min_margin,m);
    if(cgr_copy_bank(cell,CGR_SLOW,slow)!=CGR_OK)return A_NATIVE;
    double start=b_loss(slow,x,y);if(!isfinite(start))return A_NATIVE;
    if(cgr_begin(cell)!=CGR_OK)return A_NATIVE;
#define E_NATIVE(expr) do{if((expr)!=CGR_OK){rc=A_NATIVE;goto abort;}}while(0)
#define E_GATE(bank) do{rc=a_gate(cell,bank,&a,&m);if(rc)goto abort;z.b.min_margin=fmin(z.b.min_margin,m);}while(0)
#define E_INJECT(n) do{if(fault==(n)){rc=E_FAULT;goto abort;}}while(0)
    E_NATIVE(cgr_observe(cell,obs,x,y));
    for(unsigned t=0;t<CGR_STEPS;t++){
        double p[CGR_PARAMS],dir[CGR_PARAMS],corrected[CGR_PARAMS];
        E_NATIVE(cgr_copy_bank(cell,CGR_STAGED_FAST,fast));
        double loss=b_loss(fast,x,y);if(!isfinite(loss)){rc=A_NATIVE;goto abort;}
        E_NATIVE(cgr_propose_update(cell));E_NATIVE(cgr_copy_bank(cell,CGR_PROPOSAL,p));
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
            rc=e_replace(cell,t,p,corrected,&a);if(rc)goto abort;
        }
        E_GATE(CGR_PROPOSAL);E_NATIVE(cgr_learn(cell));E_GATE(CGR_STAGED_FAST);
        z.accepted++;E_INJECT(t+1u);
    }
    E_NATIVE(cgr_consolidate(cell));E_GATE(CGR_STAGED_SLOW);E_INJECT(9);
    E_NATIVE(cgr_copy_bank(cell,CGR_STAGED_SLOW,slow));
    double end=b_loss(slow,x,y);if(!isfinite(end)||!(end<start-B_EPS)){rc=A_DENIED;goto abort;}
    E_NATIVE(cgr_reset_fast(cell));E_GATE(CGR_STAGED_FAST);E_INJECT(10);
    /* Revalidate exact witness at publication boundary. Exclusive ownership is
       required; this is not concurrency or authenticated evidence handling. */
    a_anchor again;rc=f_derive(c,g,r,src,dst,witness,&again);if(rc)goto abort;
    if(a.n!=again.n||memcmp(a.x,again.x,sizeof a.x)||memcmp(a.label,again.label,sizeof a.label)){rc=E_STALE;goto abort;}
    E_INJECT(11);
    E_NATIVE(cgr_commit(cell));*report=z;return PC_OK;
abort:
    if(cgr_abort(cell)!=CGR_OK)rc=A_NATIVE;
    return rc; /* report remains unchanged on refusal */
#undef E_NATIVE
#undef E_GATE
#undef E_INJECT
}
