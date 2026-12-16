extern void bad_cb(char *);

struct Box0 {
	outer_fn_t fn;
};

void test_tu0(outer_fn_t plain, const outer_fn_t cfn, outer_fn_t *pfn,
	      outer_fn_t afn[1], struct Box0 b)
{
	plain(bad_cb);
	cfn(bad_cb);
	(*pfn)(bad_cb);
	afn[0](bad_cb);
	b.fn(bad_cb);
}
