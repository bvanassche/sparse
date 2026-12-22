/*
 * Do not replace a load from a local aggregate with a loop-varying SSA value
 * when another predecessor path reaches function entry without overwriting
 * the slot.
 */
struct S {
	int x;
};

struct S2 {
	int x;
	int y;
};

int f_loop(int n)
{
	struct S s;
	int sum = 0;

	for (int i = 0; i < n; i++) {
		int t = i + 100;

		if (i == 0)
			s.x = t;
		sum += s.x;
	}
	return sum;
}

int f_dowhile(int n)
{
	struct S s;
	int i = 0;

	do {
		int t = i + 100;

		if (i == 0)
			s.x = t;
		i++;
	} while (i < n);
	return s.x;
}

int f_loop2(int n)
{
	struct S2 s;
	int sum = 0;

	for (int i = 0; i < n; i++) {
		int t = i + 100;

		if (i == 0) {
			s.x = t;
			s.y = 42;
		}
		sum += s.x + s.y;
	}
	return sum;
}

int f_dowhile2(int n)
{
	struct S2 s;
	int i = 0;

	do {
		int t = i + 100;

		if (i == 0) {
			s.x = t;
			s.y = 42;
		}
		i++;
	} while (i < n);
	return s.x + s.y;
}

/*
 * check-name: memops-loop-store-all-same
 * check-command: test-linearize -Wno-decl $file
 * check-output-ignore
 * check-output-pattern(2): select\\.32
 * check-output-pattern(2): load\\.32
 */
