/*
 * Exercise switch break outside a loop (and inside a loop) and register reuse
 * when the same operand appears twice in select/binop.
 */
extern void sink(int x);

int switch_no_loop(int a)
{
	int r = 0;

	switch (a) {
	case 0:
		r = 1;
		break;
	case 1:
		r = 2;
		break;
	default:
		r = 3;
		break;
	}
	return r;
}

int switch_in_loop(int n)
{
	int sum = 0;
	int i;

	for (i = 0; i < n; i++) {
		switch (i) {
		case 0:
			sum = sum + 1;
			break;
		case 1:
			continue;
		default:
			sum = sum + 2;
			break;
		}
	}
	return sum;
}

int select_same(int c, int x)
{
	int y = c ? x : x;
	return y + y;
}

/*
 * check-name: compile-i386-edge
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^switch_no_loop:
 * check-output-contains: ^switch_in_loop:
 * check-output-pattern(3): jmp[[:space:]]*\\.L2[[:space:]]*# 'break'
 * check-output-pattern(2): jmp[[:space:]]*\\.L7[[:space:]]*# 'break'
 * check-output-contains: jmp[[:space:]]*\\.L5[[:space:]]*# 'continue'
 * check-output-excludes: jmp[[:space:]]*\\.L4[[:space:]]*# 'break'
 * check-output-contains: ^select_same:
 */
