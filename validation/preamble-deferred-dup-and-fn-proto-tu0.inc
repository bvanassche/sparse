void tu0_use5(fn5b_t *p, bw5_t x)
{
	fn5a(1U);
	fp6(x);
	p(1);
}

_Static_assert(sizeof(bw5_t) == 4 && sizeof(struct box5) == 4, "tu0");
