static int tu_fn_callee(int x);
static int tu_obj_callee(int x);

int pre_fn(int x)
{
	return tu_fn_callee(x) + 1;
}

int (*pre_fp)(int) = tu_obj_callee;
