int tu1_f(void)
{
	return check_pinned_typeof_struct(0) + check_same_tu_compat() +
	       check_same_tu_compat();
}
