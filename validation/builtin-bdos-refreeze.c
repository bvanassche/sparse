/*
 * parse_uneval_depth, expr_has_call_or_stmt(), and refreeze_uneval_expr() must
 * handle __builtin_dynamic_object_size() (including block-scope auto decls and
 * nested compile-time unevaluated builtins) just like __builtin_object_size()
 * so forward-declared enum/struct layouts are not prematurely frozen.
 */
int test_bdos_vla(int n)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	auto r = sizeof(__typeof__(int[({
		__SIZE_TYPE__ x = __builtin_dynamic_object_size(
			&((struct box2){ .pad = 1, .e = (enum e2)2 }), 0);
		(int)x + n;
	})]));
	_Static_assert(sizeof(r) > 0, "r2");
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box2) == 16 && sizeof(struct box2) == 32,
		       "bdos_not_frozen");
	return (int)r;
}

__SIZE_TYPE__ test_bdos_auto_decl(void)
{
	enum e3 : unsigned char;
	struct box3 { char pad; enum e3 e; };
	auto r = __builtin_dynamic_object_size(
		(char (*)[({
			auto p = &((struct box3){ .pad = 1, .e = (enum e3)2 }).e;
			_Static_assert(sizeof(p) > 0, "p3");
			1;
		})])0, 0);
	_Static_assert(sizeof(r) > 0, "r3");
	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box3) == 16 && sizeof(struct box3) == 32,
		       "bdos_auto");
	return r;
}

int test_bdos_vla_bcp(int n)
{
	enum e4 : unsigned char;
	struct box4 { char pad; enum e4 e; };
	auto r = sizeof(__typeof__(int[({
		__SIZE_TYPE__ x = __builtin_dynamic_object_size(
			&((struct box4){ .pad = __builtin_constant_p(1), .e = (enum e4)2 }), 0);
		(int)x + n;
	})]));
	_Static_assert(sizeof(r) > 0, "r4");
	enum e4 : unsigned char { E4 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box4) == 16 && sizeof(struct box4) == 32,
		       "bdos_bcp_not_frozen");
	return (int)r;
}

/*
 * check-name: builtin-bdos-refreeze
 * check-command: test-linearize -std=gnu23 -Wno-decl -Wno-vla $file
 *
 * check-output-ignore
 * check-output-pattern(2): add\\.32.*\\$32
 */
