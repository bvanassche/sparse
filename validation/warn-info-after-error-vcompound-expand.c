static void cleanup_int(int *p)
{
	(void)p;
}

static int bad_expand(int c)
{
	if (c)
		__context__(1);
	goto out;
	{
		int x __attribute__((cleanup(cleanup_int))) = 0;
	out:
		return x;
	}
}

static struct s_compound { int a; } gs = { .a = 1 };

/*
 * check-name: warn-info-after-error-vcompound-expand
 * check-command: sparse -Wno-decl -Wcontext -vcompound $file
 *
 * check-error-start
warn-info-after-error-vcompound-expand.c:10:9: error: jump bypasses initialization of variable 'x' with cleanup attribute
warn-info-after-error-vcompound-expand.c:18:37: struct s_compound static [toplevel] gs: compound size 4, alignment 4
 * check-error-end
 */
