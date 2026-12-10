int tu1_use(int c)
{
	assign_sv();
	assign_sfp();
	(void)cond_sfp(c);
	return check_sz(0) + check_type_sz(0) + check_al(0) +
	       check_off(0) + check_ptr(0) + cmp_sfp();
}
