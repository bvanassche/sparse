typedef unsigned _BitInt(8) __attribute__((bitwise)) bi8_bw;
typedef unsigned _BitInt(16) __attribute__((bitwise)) bi16_bw;

static void check_bitint_no_foul(bi8_bw a, bi16_bw b)
{
	bi8_bw c = ~a;
	bi16_bw d = ~b;

	_Static_assert(sizeof(~a) == sizeof(a), "bi8_bw ~ must not promote");
	_Static_assert(sizeof(~b) == sizeof(b), "bi16_bw ~ must not promote");
	_Static_assert(sizeof(a | c) == sizeof(a), "bi8_bw | must not promote");
	(void)d;
}

/*
 * check-name: bitwise-bitint-no-foul
 * check-command: sparse -std=gnu23 -Wbitwise $file
 */
