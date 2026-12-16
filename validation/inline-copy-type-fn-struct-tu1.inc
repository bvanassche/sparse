int tu1(int c)
{
	file_anon_t a = check_file_anon_struct();
	return check_fn_hasattr(0) + check_fn_param_choose(c) +
	       check_struct_hasattr(0) + check_union_hasattr(0) +
	       check_named_local_struct(0, c) + check_static_local_struct() +
	       (int)sizeof(a);
}
