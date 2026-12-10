/*
 * Unreplaced declarations inside inline functions (static locals using
 * typeof / typeof_unqual / __auto_type / C23 auto and nested functions,
 * whether inline or non-inline) must pin referenced body-local tags so
 * call-site copies agree on the same tag type.
 */
static inline int f_typeof_var(void)
{
	struct ls { int a; };
	struct ls y = { 1 };
	static typeof(y) cached;
	cached = y;
	return cached.a;
}

static inline int f_typeof_unqual(void)
{
	struct ls { int a; };
	const struct ls y = { 1 };
	static typeof_unqual(y) cached;
	cached = y;
	return cached.a;
}

static inline int f_autotype(void)
{
	struct ls { int a; };
	static __auto_type cached = (struct ls){ 1 };
	struct ls y = cached;
	cached = y;
	return y.a;
}

static inline int f_c23_auto(void)
{
	struct ls { int a; };
	static auto cached = (struct ls){ 1 };
	struct ls y = cached;
	cached = y;
	return y.a;
}

static inline int f_nested_fn_typeof(void)
{
	struct ls { int a; };
	struct ls y = { 1 };
	typeof(y) helper(void) { return y; }
	struct ls z = helper();
	return z.a;
}

static inline int outer_noninline_return_os(void)
{
	struct os { int x; };
	struct os make_os(void) { struct os tmp = { 42 }; return tmp; }
	struct os v = make_os();
	return v.x;
}

static inline int outer_noninline_param_os(void)
{
	struct os { int x; };
	int read_os(struct os p) { return p.x; }
	struct os v = { 42 };
	return read_os(v);
}

static inline int outer_inline_param_os(void)
{
	struct os { int x; };
	inline int read_os(struct os p) { return p.x; }
	struct os v = { 42 };
	return read_os(v);
}

static inline int outer_inline_return_os(void)
{
	struct os { int x; };
	inline struct os make_os(void) { struct os tmp = { 42 }; return tmp; }
	struct os v = make_os();
	return v.x;
}

static inline int outer_auto_chain_typeof(void)
{
	struct ls { int a; };
	auto y = (struct ls){ 3 };
	static typeof(y) cached;
	cached = y;
	return cached.a;
}

static inline int outer_nested_inline_typeof_init(void)
{
	struct ls { int a; };
	inline struct ls helper(void) { struct ls t = { 42 }; return t; }
	struct ls v = { 42 };
	typeof(helper()) w = v;
	return w.a;
}

static inline int outer_nested_inline_typeof_assign(void)
{
	struct ls { int a; };
	inline struct ls helper(void) { struct ls t = { 42 }; return t; }
	typeof(helper()) w;
	struct ls v = { 42 };
	w = v;
	return w.a;
}

static inline int outer_nested_inline_has_attr(void)
{
	struct ls { int a; };
	inline struct ls helper(void) { struct ls t = { 42 }; return t; }
	return __builtin_has_attribute(({ struct ls w = helper(); w; }), aligned);
}

static inline int outer_nested_inline_range(void)
{
	struct ls { int a; };
	inline struct ls helper(void) { struct ls t = { 42 }; return t; }
	__range__(({ struct ls w = helper(); w.a; }), 0, 100);
	return 42;
}

static inline int outer_nested_inline_offsetof(void)
{
	struct ls { int a; int arr[4]; };
	inline struct ls helper(void) { struct ls t = { 42, { 1 } }; return t; }
	return (int)__builtin_offsetof(struct ls, arr[({ struct ls w = helper(); w.a & 1; })]);
}

static inline int outer_nested_inline_context(void)
{
	struct ls { int a; };
	inline struct ls helper(void) { struct ls t = { 42 }; return t; }
	__context__(({ struct ls w = helper(); &w; }), 1);
	__context__(({ struct ls w = helper(); &w; }), -1);
	return 42;
}

static inline int outer_block_extern_typeof(void)
{
	struct ls { int a; };
	extern struct ls ext_var;
	typeof(ext_var) w;
	struct ls v = { 42 };
	w = v;
	return w.a;
}

int driver(void)
{
	return f_typeof_var() + f_typeof_unqual() + f_autotype() +
	       f_c23_auto() + f_nested_fn_typeof() +
	       outer_noninline_return_os() + outer_noninline_param_os() +
	       outer_inline_param_os() + outer_inline_return_os() +
	       outer_auto_chain_typeof() +
	       outer_nested_inline_typeof_init() +
	       outer_nested_inline_typeof_assign() +
	       outer_nested_inline_has_attr() +
	       outer_nested_inline_range() +
	       outer_nested_inline_offsetof() +
	       outer_nested_inline_context() +
	       outer_block_extern_typeof();
}

/*
 * check-name: inline-copy-local-tag-pin
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
