int f_and(int x)
{
	if ((x > 10) & (x < 5))
		return 1 << 99;
	return 0;
}

int f_switch(int x)
{
	if (x < 5) {
		switch (x) {
		case 10:
			return 1 << 99;
		default:
			return 1;
		}
	}
	return 0;
}

int f_mul(int x)
{
	if (x >= 0 && x <= 3) {
		if (x * 2 == 5)
			return 1 << 99;
	}
	return 0;
}

/*
 * check-name: vrp-prune-dead-edge
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
