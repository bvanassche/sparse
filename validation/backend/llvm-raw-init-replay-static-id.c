/*
 * Saving and restoring raw_initializer must use clone_probe_expr_replay()
 * rather than clone_probe_expr() so referenced static symbols whose types
 * mention incomplete tags are not split into detached clones.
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

void *test_cl(void)
{
	if (0)
		(void)sizeof((static struct Box){ &g_fp });
	static struct Box *bp = &(static struct Box){ &g_fp };
	return bp;
}

int test_inl(void)
{
	if (0)
		return inl_id_check();
	return inl_id_check();
}

/*
 * check-name: llvm-raw-init-replay-static-id
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl -include backend/llvm-raw-init-replay-static-id.inc $file
 *
 * check-output-ignore
 * check-output-excludes: @g_fp\\.
 * check-output-excludes: @loc_fp\\.
 * check-output-excludes: @helper\\.
 */
