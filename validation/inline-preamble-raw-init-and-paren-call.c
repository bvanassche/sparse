struct sf {
	int a;
} __attribute__((packed));

enum __attribute__((bitwise)) E11 : int { E11_A = 1 };

int f2(void)
{
	return fn_e11_raw();
}

int f2_sz(void)
{
	return call_paren();
}

/*
 * check-name: inline-preamble-raw-init-and-paren-call
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-raw-init-and-paren-call.inc ./inline-preamble-raw-init-and-paren-call-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$8$
 *
 * check-error-start
inline-preamble-raw-init-and-paren-call.c: note: in included file (through builtin):
./inline-preamble-raw-init-and-paren-call.inc:12:30: warning: cast to restricted E11
./inline-preamble-raw-init-and-paren-call.inc:12:25: warning: cast from restricted E11
 * check-error-end
 */
