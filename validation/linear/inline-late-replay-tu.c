/*
 * Preamble static inline functions accessed only during expansion (leaf via
 * caller, conditional rec(1), and pure_leaf via pure_caller) must be
 * re-uninlined, expanded, and linearized in TU1, TU2, and TU3 with each TU's
 * own inline callee definition.
 */
static inline int tu_hook(int x)
{
	return x + 1000;
}

int f3(int x)
{
	return caller(x) + rec(1) + pure_caller(x);
}

/*
 * check-name: linear-inline-late-replay-tu
 * check-command: test-linearize -Wno-decl -include linear/inline-late-replay-tu.inc linear/inline-late-replay-tu-tu1.inc linear/inline-late-replay-tu-tu2.inc $file
 *
 * check-output-ignore
 * check-output-pattern(3): ^leaf:$
 * check-output-pattern(3): ^rec:$
 * check-output-pattern(3): ^pure_leaf:$
 * check-output-contains: add\\.32.*\\$11$
 * check-output-contains: add\\.32.*\\$101$
 * check-output-contains: add\\.32.*\\$0x3e9$
 * check-output-contains: add\\.32.*\\$10$
 * check-output-contains: add\\.32.*\\$100$
 * check-output-contains: add\\.32.*\\$1000$
 */
