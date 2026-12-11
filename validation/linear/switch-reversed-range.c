int sw_signed_rev(int x)
{
	switch (x) {
	case 5 ... 3:
		return 91;
	default:
		return 11;
	}
}

int sw_unsigned_rev(unsigned int x)
{
	switch (x) {
	case 10U ... 4U:
		return 92;
	default:
		return 12;
	}
}

int sw_neg_rev(int x)
{
	switch (x) {
	case -1 ... -5:
		return 93;
	default:
		return 13;
	}
}

int sw_const_rev(void)
{
	switch (4) {
	case 5 ... 3:
		return 94;
	default:
		return 14;
	}
}

int sw_unsigned_wrap_const(void)
{
	switch (2U) {
	case 0xffffffffU ... 3U:
		return 95;
	default:
		return 15;
	}
}

int sw_fallthrough_rev(int x)
{
	switch (x) {
	case 2:
	case 5 ... 3:
		return 17;
	default:
		return 0;
	}
}

/*
 * check-name: switch-reversed-range
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: 2 ->
 * check-output-contains: ret\\.32 *\\$11$
 * check-output-contains: ret\\.32 *\\$12$
 * check-output-contains: ret\\.32 *\\$13$
 * check-output-contains: ret\\.32 *\\$14$
 * check-output-contains: ret\\.32 *\\$15$
 * check-output-contains: phisrc\\.32 .*%phi.* <- \\$17$
 * check-output-excludes: 3 \\.\\.\\. 5
 * check-output-excludes: 4 \\.\\.\\. 10
 * check-output-excludes: \\$91$
 * check-output-excludes: \\$92$
 * check-output-excludes: \\$93$
 * check-output-excludes: \\$94$
 * check-output-excludes: \\$95$
 */
