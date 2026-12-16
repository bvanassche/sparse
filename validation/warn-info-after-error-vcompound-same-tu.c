static int bad_cmp(int *p, int __attribute__((noderef)) *q)
{
	int r = (p == q);
	int *x = q;
	return r + (x != 0);
}

static struct s_compound { int a; } gs = { .a = 1 };

/*
 * check-name: warn-info-after-error-vcompound-same-tu
 * check-command: sparse -Wno-decl -vcompound $file
 *
 * check-error-start
warn-info-after-error-vcompound-same-tu.c:3:20: error: incompatible types in comparison expression (different modifiers):
warn-info-after-error-vcompound-same-tu.c:3:20:    int *
warn-info-after-error-vcompound-same-tu.c:3:20:    int [noderef] *
warn-info-after-error-vcompound-same-tu.c:8:37: struct s_compound static [toplevel] gs: compound size 4, alignment 4
 * check-error-end
 */
