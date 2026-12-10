int (*uninl_fp)(void) = use_uninl;
int (*uninl_uc_fp)(struct box_uc_uninl) = use_uc_uninl;

int tu1_run(struct box_uc x, struct box_uc_to xto, struct box_uc_tou xtou,
	    struct box_uc_tdto xtdto)
{
	(void)sizeof(u_uc_tdto_t);
	return use_loc() + use_cl() + use_scl() + use_uc(x) +
	       use_uc_to(xto) + use_uc_tou(xtou) + use_uc_tdto(xtdto) +
	       use_stat();
}
