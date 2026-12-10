int tu1_call_uaf(int n)
{
	return f_vla_uaf(n);
}

int (*tu1_fp_uaf)(int) = f_vla_uaf;

int tu1_call_stat(int n)
{
	return f_vla_stat(n);
}

int (*tu1_fp_stat)(int) = f_vla_stat;
