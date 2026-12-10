extern double fwd_d;

void *get_fwd_d(void)
{
	return &fwd_d;
}

void *get_pre_d_tu2(void)
{
	return &pre_d;
}

double fwd_d = 1.5;

/*
 * check-name: compile-i386-fwd-float
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-fwd-float.inc backend/compile-i386-fwd-float-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: movl[[:space:]]*\\$fwd_d, %eax
 * check-output-pattern(2): movl[[:space:]]*\\$pre_d, %eax
 * check-output-contains: \\.quad[[:space:]]*0x3ff8000000000000
 */
