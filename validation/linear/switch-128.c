int sw_u128(unsigned _BitInt(128) x)
{
	switch (x) {
	case 0x8000000000000000uwb:
		return 1;
	case ((unsigned _BitInt(128))1 << 70):
		return 2;
	default:
		return 0;
	}
}

int sw_fold_neg_i128(void)
{
	switch ((__int128)-1wb) {
	case 0xffffffffffffffffwb:
		return 1;
	default:
		return 2;
	}
}

int sw_fold_sbi2(void)
{
	switch (-1wb) {
	case -1:
		return 7;
	default:
		return 9;
	}
}

/*
 * check-name: switch-128
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: 0x8000000000000000 ->
 * check-output-contains: 0x400000000000000000 ->
 * check-output-contains: ret\\.32 *\\$2$
 * check-output-contains: ret\\.32 *\\$7$
 */
