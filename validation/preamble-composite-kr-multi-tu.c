struct sf {
	int a;
} __attribute__((packed));

_Static_assert(sizeof(bw_t) == 8, "tu2 bw_t");

void f2(bw_t x);

void tu2(void)
{
	bw_t a = 0;

	ufn(a);
	cb_kr_inl(f2);
}

/*
 * check-name: preamble-composite-kr-multi-tu
 * check-command: sparse -std=gnu11 -Wbitwise -Wbitwise-pointer -Wno-decl -include ./preamble-composite-kr-multi-tu.inc ./preamble-composite-kr-multi-tu-tu1.inc $file
 *
 * check-error-start
command-line: note: in included file (through builtin):
./preamble-composite-kr-multi-tu.inc:13:9: warning: non-ANSI definition of function 'cb_kr_inl'
 * check-error-end
 */
