/*
 * Probing a VLA dimension containing a switch statement inside _Alignof()
 * must deep-clone switch_case->symbol_list and rebind case_label->stmt to the
 * cloned STMT_CASE so live case expressions are not mutated before tag
 * re-examination and warnings are not emitted twice.
 */
int test_probe_switch_vla(int n, int x)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	typedef char vla_t[({
		int out = n;
		switch (x) {
		case sizeof(struct box1):
			out += 100;
			break;
		case 2:
			out += 200;
			break;
		}
		out;
	})];
	enum { A = _Alignof(vla_t) };
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	vla_t a;
	return (int)sizeof(a) + A;
}

int test_probe_switch_bool(int n, int x)
{
	typedef char vla2_t[({
		int out = n;
		switch (x) {
		case sizeof(_Bool):
			out += 10;
			break;
		}
		out;
	})];
	enum { B = _Alignof(vla2_t) };
	vla2_t b;
	return (int)sizeof(b) + B;
}

/*
 * check-name: reexam-probe-switch
 * check-command: test-linearize -std=gnu23 -Wno-decl -Wno-vla -Wsizeof-bool $file
 *
 * check-output-ignore
 * check-output-contains: switch\\.32.*[, ]2 -> .*[, ]32 ->
 * check-output-excludes: switch\\.32.*[, ]2 -> .*[, ]2 ->
 * check-error-start
reexam-probe-switch.c:34:22: warning: expression using sizeof _Bool
 * check-error-end
 */
