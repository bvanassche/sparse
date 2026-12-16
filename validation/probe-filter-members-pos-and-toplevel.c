/*
 * Readonly probe member filtering must not prematurely examine shared tags
 * referenced through positional initializers or unexamined top-level structs,
 * which would silently swallow hard errors on later real uses.
 */
struct bad_pos;
struct holder_pos {
	struct bad_pos (*p)[2];
};

int exam_holder_pos(void)
{
	return (int)sizeof(struct holder_pos);
}

struct bad_pos {
	struct bad_pos self;
};

extern void *side_effect(void);

unsigned long test_pos_init_probe(void)
{
	return __builtin_object_size(
		_Generic((struct holder_pos){ (int *)0 },
			 struct holder_pos: (void *)0,
			 default: side_effect()),
		0);
}

int trigger_pos_after(void)
{
	return (int)sizeof(struct bad_pos);
}

struct bad_top;
struct holder_top {
	struct bad_top *p;
};

int exam_holder_top(void)
{
	return (int)sizeof(struct holder_top);
}

struct outer_top {
	struct holder_top h;
	int arr[sizeof(*((struct holder_top *)0)->p)];
};

struct bad_top {
	struct bad_top self;
};

extern struct outer_top g_outer_top;

unsigned long test_top_struct_probe(void)
{
	return __builtin_object_size(&g_outer_top, 0);
}

int trigger_top_after(void)
{
	return (int)sizeof(struct bad_top);
}

/*
 * check-name: probe-filter-members-pos-and-toplevel
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
probe-filter-members-pos-and-toplevel.c:17:24: error: field 'self' has incomplete type 'struct bad_pos'
probe-filter-members-pos-and-toplevel.c:52:24: error: field 'self' has incomplete type 'struct bad_top'
 * check-error-end
 */
