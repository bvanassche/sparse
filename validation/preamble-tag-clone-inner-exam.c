void step1(void)
{
	struct S *p = get_sp();
	bw_t a;

	(void)p;
	_Static_assert(sizeof(a) == 2, "before align");
}

enum __attribute__((aligned(16))) E : unsigned char;

void step2(void)
{
	bw_t b;
	struct S s2;

	_Static_assert(sizeof(b) == 8, "after align bw_t");
	_Static_assert(sizeof(s2) == 8, "after align struct S");
}

/*
 * check-name: preamble-tag-clone-inner-exam
 * check-command: sparse -std=gnu23 -Wno-decl -include preamble-tag-clone-inner-exam.inc $file
 */
