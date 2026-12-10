void tu1_uneval(void)
{
	(void)sizeof(td_sz_t);
	(void)sizeof(td_al_t);
	(void)sizeof(td_gen_t);
	(void)sizeof(td_attr_t);
	(void)sizeof(td_uc_to_t);
	(void)sizeof(g_ce);
	(void)sizeof(g_auto);
}

int tu1_vla(void)
{
	vla_pv_t *p = (void *)0;

	(void)sizeof(vla_sv_t);
	return p != (void *)0;
}
