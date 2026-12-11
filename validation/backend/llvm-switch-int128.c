int sw128(unsigned _BitInt(128) x)
{
	switch (x) {
	case 0x8000000000000000wb:
		return 1;
	case 0x400000000000000000wb:
		return 2;
	case 0xffffffffffffffffwb ... 0x10000000000000001wb:
		return 3;
	default:
		return 0;
	}
}

int sw_s80(signed _BitInt(80) x)
{
	switch (x) {
	case -2wb ... 1wb:
		return 10;
	default:
		return 20;
	}
}

/*
 * check-name: llvm-switch-int128
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: switch i128 %ARG1\\.,
 * check-output-contains: i128 9223372036854775808,
 * check-output-contains: i128 18446744073709551615,
 * check-output-contains: i128 18446744073709551616,
 * check-output-contains: i128 18446744073709551617,
 * check-output-contains: i128 1180591620717411303424,
 * check-output-contains: switch i128 %1,
 * check-output-contains: i128 -2,
 * check-output-contains: i128 1,
 */
