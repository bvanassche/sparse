/*
 * Suppressing duplicate warnings during live VLA dimension re-evaluation must
 * neither permanently silence show_info for subsequent warnings nor suppress
 * -Wbitwise diagnostics on the outer sizeof() cast to size_t.
 */
typedef int __attribute__((bitwise)) bw_t;

int check_show_info_after_vla_probe(int n)
{
	int s = (int)sizeof(int[n + ({ int *q = 1; (int)(long)q; })]);
	int *p = 1;
	return s + (int)(long)p;
}

int check_vla_bitwise_cast(bw_t n)
{
	return (int)sizeof(int[n]);
}

/*
 * check-name: reexam-probe-vla-warn
 * check-command: sparse -Wno-decl -Wno-vla -Wbitwise $file
 *
 * check-error-start
reexam-probe-vla-warn.c:10:49: warning: incorrect type in initializer (different base types)
reexam-probe-vla-warn.c:10:49:    expected int *q
reexam-probe-vla-warn.c:10:49:    got int
reexam-probe-vla-warn.c:11:18: warning: incorrect type in initializer (different base types)
reexam-probe-vla-warn.c:11:18:    expected int *p
reexam-probe-vla-warn.c:11:18:    got int
reexam-probe-vla-warn.c:17:21: warning: cast from restricted bw_t
 * check-error-end
 */
