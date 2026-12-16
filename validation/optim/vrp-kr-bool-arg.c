/*
 * VRP must track the promoted ABI width/sign of K&R _Bool parameters so
 * impossible branches on b != 0 && b != 1 are eliminated without false shift
 * warnings.
 */
unsigned long long kr_bool_vrp(b)
	_Bool b;
{
	if (b != 0 && b != 1)
		return 1ULL << 100;
	return b;
}

/*
 * check-name: vrp-kr-bool-arg
 * check-command: test-linearize -m64 -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-output-ignore
 * check-output-excludes: shl\.64.*\$100
 */
