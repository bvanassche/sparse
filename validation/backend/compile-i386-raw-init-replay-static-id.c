/*
 * Saving and restoring raw_initializer must preserve static symbol identity
 * for compile-i386 code generation as well.
 */
static void (*g_fp)(struct Inc *) = helper;

void test_sw(int x)
{
	switch (x) {
		static struct Box b = { &g_fp };
	case 1:
		(void)b;
	}
}

int test_inl(void)
{
	if (0)
		return inl_id_check();
	return inl_id_check();
}

/*
 * check-name: compile-i386-raw-init-replay-static-id
 * check-command: compile -m32 -std=gnu23 -Wno-decl -include backend/llvm-raw-init-replay-static-id.inc $file
 *
 * check-output-ignore
 * check-output-contains: \\.long[[:space:]]*\\.L
 * check-output-excludes: \\.zero[[:space:]]*8
 */
