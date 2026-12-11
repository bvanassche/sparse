void die_now(int) [[]] __attribute__((noreturn));

int caller(int x)
{
	if (x)
		die_now(x);
	return 1;
}

static void cl(void *p)
{
	(void)p;
}

void use_cl(void)
{
	void (*fp)(int) [[]] __attribute__((cleanup(cl))) = (void *)0;
	(void)fp;
}

/*
 * check-name: c23-attr-fn-gnu
 * check-command: test-linearize -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: call.*die_now
 * check-output-contains: unreachable
 * check-output-contains: call.*cl,
 */
