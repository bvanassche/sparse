int tu1_unpacked(void)
{
	return (f_typeof_scalar() == 2) +
	       (f_td_scalar() == 2) * 0x10 +
	       (f_cl_ptr() == 2) * 0x100 +
	       (f_td_cl_ptr() == 2) * 0x1000 +
	       (f_const_typeof_scalar() == 2) * 0x10000 +
	       (f_chain_auto() == sizeof(int)) * 0x100000 +
	       (f_constexpr_auto() == 2) * 0x1000000 +
	       (f_stmt_expr_ptr() == 2) * 0x10000000;
}
