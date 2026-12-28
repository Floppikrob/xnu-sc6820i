# patch_avc.py: what is changed in libavc's encoder for this phone (once). Blocks in which only the sensor's noise changed are left as they were.
import os
os.chdir(os.path.dirname(os.path.abspath(__file__))+'/../libavc-1.11.1/encoder')
def ed(p,l):
    s=open(p,newline='').read(); n='\r\n' if '\r\n' in s else '\n'; s=s.replace('\r\n','\n')
    for a,b in l: assert s.count(a)==1,(p,s.count(a),a[:60]); s=s.replace(a,b)
    open(p,'w',newline='').write(s.replace('\n',n))
ed('ih264e_utils.c',[('''            ps_qp_params->pu2_sad_thrsh[8] = u4_satdq_t / MAX(MAX3(pu2_smat[0], pu2_smat[2], pu2_smat[8]), pu2_smat[10]);
''','''            ps_qp_params->pu2_sad_thrsh[8] = u4_satdq_t / MAX(MAX3(pu2_smat[0], pu2_smat[2], pu2_smat[8]), pu2_smat[10]);
            {
                extern int star264e_calm;       /* in quarters: how much more than what is lost anyway may be lost */

                for (i = 0; i < 9; i++)
                    ps_qp_params->pu2_sad_thrsh[i] = (UWORD16) (ps_qp_params->pu2_sad_thrsh[i] * star264e_calm / 4);
            }
''')])
ed('ih264e_me.c',[('''                        ps_me_ctxt->u4_subpel_buf_strd,
                        ps_proc->u4_bst_spel_buf_strd, MB_SIZE, MB_SIZE,
                        NULL, 0);
    }

    /**********************************************************************
     * Now get the minimum of MB part sads by searching over all ref lists
     **********************************************************************/
    ps_proc->ps_pu->s_me_info[PRED_L0].s_mv.i2_mvx =''','''                        ps_me_ctxt->u4_subpel_buf_strd,
                        ps_proc->u4_bst_spel_buf_strd, MB_SIZE, MB_SIZE,
                        NULL, 0);
    }

    /* Is what is left at the place found only noise? */
    if (!ps_me_ctxt->u4_min_sad_reached && ps_codec->s_cfg.u4_enable_satqd)
    {
        mb_part_ctxt *ps_best = &ps_me_ctxt->as_mb_part[PRED_L0];
        UWORD8 *pu1_best = ps_best->pu1_best_hpel_buf;
        WORD32 i4_strd = ps_me_ctxt->u4_subpel_buf_strd, i4_sad;
        UWORD32 u4_nonzero;

        if (!pu1_best || !((ps_best->s_mv_curr.i2_mvx | ps_best->s_mv_curr.i2_mvy) & 3))
        {
            pu1_best = ps_me_ctxt->apu1_ref_buf_luma[PRED_L0] + (ps_best->s_mv_curr.i2_mvx >> 2)
                            + (ps_best->s_mv_curr.i2_mvy >> 2) * i4_rec_strd;
            i4_strd = i4_rec_strd;
        }
        ps_me_ctxt->pf_ime_compute_sad_stat_luma_16x16(ps_me_ctxt->pu1_src_buf_luma, pu1_best, ps_me_ctxt->i4_src_strd,
                                                       i4_strd, ps_me_ctxt->pu2_sad_thrsh, &i4_sad, &u4_nonzero);
        if (!u4_nonzero)
        {
            ps_me_ctxt->u4_min_sad_reached = 1;
            ps_me_ctxt->i4_min_sad = 0;
        }
    }

    /**********************************************************************
     * Now get the minimum of MB part sads by searching over all ref lists
     **********************************************************************/
    ps_proc->ps_pu->s_me_info[PRED_L0].s_mv.i2_mvx =''')])
ed('ih264e_core_coding.c',[('''    ih264e_motion_comp_chroma(ps_proc);

''','''    ih264e_motion_comp_chroma(ps_proc);

    /* If the light has not changed and the colour hardly, it stays too. */
    if (ps_proc->u4_min_sad_reached && ps_proc->u4_min_sad == 0)
    {
        extern int star264e_same(const UWORD8 *a, WORD32 sa, const UWORD8 *b, WORD32 sb);

        if (star264e_same(pu1_curr_mb, i4_src_strd, pu1_pred_mb, i4_pred_strd))
        {
            ps_codec->pf_inter_pred_luma_copy(pu1_pred_mb, pu1_rec_mb, i4_pred_strd,
                                              i4_rec_strd, MB_SIZE >> 1, MB_SIZE, NULL, 0);
            return 0;
        }
    }

''')])
