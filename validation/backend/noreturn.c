extern void die_fn(void) __attribute__((noreturn));

int call_noreturn(int x);
int call_noreturn(int x)
{
	if (x)
		die_fn();
	return 0;
}

void always_noreturn(void);
void always_noreturn(void)
{
	die_fn();
}

/*
 * check-name: backend-noreturn
 * check-command: sparse-llvm-dis -m64 $file
 *
 * check-output-ignore
 * check-output-contains: call void @die_fn()
 * check-output-pattern(2): unreachable
 */
