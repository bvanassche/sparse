void cse_cmp_and_unop(int x, int y,
		      unsigned _BitInt(5) *out_not5a,
		      unsigned _BitInt(5) *out_not5b,
		      unsigned _BitInt(5) *out_neg5,
		      unsigned _BitInt(5) *out_add5a,
		      unsigned _BitInt(5) *out_add5b,
		      unsigned _BitInt(6) *out_not6,
		      unsigned _BitInt(6) *out_add6,
		      signed _BitInt(5) *out_negs5,
		      unsigned char *out_notuc)
{
	unsigned _BitInt(5) a5 = (unsigned _BitInt(5))(x == y);
	unsigned _BitInt(5) b5 = (unsigned _BitInt(5))(y == x);
	unsigned _BitInt(6) a6 = (unsigned _BitInt(6))(x == y);
	signed _BitInt(5) as5 = (signed _BitInt(5))(y == x);
	unsigned char auc = (unsigned char)(y == x);

	*out_not5a = ~a5;
	*out_not5b = ~b5;
	*out_neg5 = -a5;
	*out_add5a = a5 + (unsigned _BitInt(5))3;
	*out_add5b = (unsigned _BitInt(5))3 + b5;
	*out_not6 = ~a6;
	*out_add6 = a6 + (unsigned _BitInt(6))3;
	*out_negs5 = -as5;
	*out_notuc = ~auc;
}

void cse_sel(int c,
	     unsigned _BitInt(5) *p5a, unsigned _BitInt(5) *p5b,
	     unsigned _BitInt(6) *p6, signed _BitInt(5) *ps5,
	     unsigned char *puc)
{
	*p5a = c ? (unsigned _BitInt(5))2 : (unsigned _BitInt(5))3;
	*p5b = c ? (unsigned _BitInt(5))2 : (unsigned _BitInt(5))3;
	*p6  = c ? (unsigned _BitInt(6))2 : (unsigned _BitInt(6))3;
	*ps5 = c ? (signed _BitInt(5))2 : (signed _BitInt(5))3;
	*puc = c ? (unsigned char)2 : (unsigned char)3;
}

void cse_phi(int c,
	     unsigned _BitInt(5) *p5a, unsigned _BitInt(5) *p5b,
	     unsigned _BitInt(6) *p6, signed _BitInt(5) *ps5,
	     unsigned char *puc)
{
	unsigned _BitInt(5) a5a, a5b;
	unsigned _BitInt(6) a6;
	signed _BitInt(5) as5;
	unsigned char auc;

	switch (c) {
	case 0:
		a5a = 1;
		a5b = 1;
		a6 = 1;
		as5 = 1;
		auc = 1;
		break;
	case 1:
		a5a = 2;
		a5b = 2;
		a6 = 2;
		as5 = 2;
		auc = 2;
		break;
	default:
		a5a = 3;
		a5b = 3;
		a6 = 3;
		as5 = 3;
		auc = 3;
		break;
	}
	*p5a = a5a;
	*p5b = a5b;
	*p6 = a6;
	*ps5 = as5;
	*puc = auc;
}

void cse_ptrtu(int *p,
	       unsigned _BitInt(37) *p37a, unsigned _BitInt(37) *p37b,
	       unsigned _BitInt(38) *p38, signed _BitInt(37) *ps37)
{
	*p37a = (unsigned _BitInt(37))p;
	*p37b = (unsigned _BitInt(37))p;
	*p38  = (unsigned _BitInt(38))p;
	*ps37 = (signed _BitInt(37))p;
}

/*
 * check-name: bitint-cse-subcontainer
 * check-command: test-linearize -m64 -std=c23 -Wno-decl -Wno-pointer-to-int-cast $file
 *
 * check-output-ignore
 * check-output-pattern(4): seteq\\.8
 * check-output-pattern(3): not\\.8
 * check-output-pattern(2): neg\\.8
 * check-output-pattern(2): add\\.8
 * check-output-pattern(3): select\\.8
 * check-output-pattern(1): select\\.32
 * check-output-pattern(4): phi\\.8
 * check-output-pattern(3): ptrtu\\.64
 */
