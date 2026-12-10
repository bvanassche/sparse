/*
 * Redeclared -include preamble inline functions with __force parameters must
 * normalize _Bool arguments without triggering false context-imbalance
 * warnings and without warning on __force pointer conversions.
 */
void call_pre_ctx(int __user *p)
{
	lock();
	if (pre_bool(2) && pre_ptr_err(p) >= 0)
		unlock();
	else
		unlock();
}

static inline _Bool local_bool(_Bool __attribute__((force)) b)
{
	return b;
}
static inline _Bool local_bool(_Bool __attribute__((force)) b);

void call_pre_always(void)
{
	lock();
	if (pre_bool(2) && local_bool(2))
		unlock();
}

/*
 * check-name: extern-redecl-include-force-arg
 * check-command: sparse -Wno-decl -include ./extern-redecl-include-force-arg.inc $file
 */
