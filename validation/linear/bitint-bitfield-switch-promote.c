typedef unsigned _BitInt(40) ubi40;

struct bs {
	const ubi40 b : 20;
};

static int sw_bitint_bf(struct bs *p)
{
	switch (p->b) {
	case -1:
		return 1;
	case 0xfffffULL:
		return 2;
	case (1ULL << 35):
		return 3;
	}
	return 0;
}

/*
 * check-name: bitint-bitfield-switch-promote
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: switch\\.20 *%r.*, 1048575 ->
 * check-output-excludes: [-]1 ->
 */
