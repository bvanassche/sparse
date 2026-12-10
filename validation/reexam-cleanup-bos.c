/*
 * copy_cleanup_expression() copies already-evaluated cleanup calls for direct
 * linearization (copy_allow_unreplaced = true). It must not discard ctype or
 * restore unevaluated raw_args, which would drop the __builtin_object_size()
 * call and emit a VOID store (crashing sparse-llvm).
 */
extern char *get_buf(void);
int g_cleanup_bos;
enum e_cl : unsigned char;
struct box_cl { char pad; enum e_cl e; };

static inline void clean_fn(int *p)
{
	char *q = get_buf();
	g_cleanup_bos = (int)__builtin_object_size(q + ((struct box_cl){ .pad = 1 }).e, 0);
	(void)p;
}

int test_cleanup_bos(int c)
{
	int x __attribute__((cleanup(clean_fn))) = 0;

	if (c)
		return 1;
	return x;
}

/*
 * check-name: reexam-cleanup-bos
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): call\\.[0-9]* .* __builtin_object_size
 * check-output-excludes: VOID
 */
