#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct S;
typedef void (*def_cb1)(typeof(((struct S *)0)->x));
def_cb1 g_mid;
typedef void (*def_cb1)();

typedef void (*def_cb2)();
typedef void (*def_cb2)(typeof(((struct S *)0)->x));
def_cb2 g_after;

struct S {
	be32 x;
};

static void call_block(int plain)
{
	typedef void (*blk_cb)(typeof(((struct S *)0)->x));
	blk_cb b_mid = (void *)0;
	typedef void (*blk_cb)();
	blk_cb b_after = (void *)0;

	b_mid(plain);
	b_after(plain);
}

static void call_globals(int plain)
{
	g_mid(plain);
	g_after(plain);
	call_block(plain);
}

struct S_alias;
typedef void (*alias_proto)(be32);
typedef typeof(((struct S_alias *)0)->fn) T_alias_chain;
typedef T_alias_chain U_alias_chain;
static void use_u_chain(U_alias_chain p, int plain)
{
	p(plain);
}
typedef alias_proto T_alias_chain;

typedef typeof(((struct S_alias *)0)->fn) cb_alias_redecl;
typedef void (*cb_alias_redecl)();
static void use_cb_alias_redecl(cb_alias_redecl f, int plain)
{
	f(plain);
}
typedef alias_proto cb_alias_redecl;

typedef typeof(T_alias_chain) T_typeof_alias;
static void use_typeof_alias(T_typeof_alias f, int plain)
{
	f(plain);
}

struct S_alias {
	void (*fn)();
};

/*
 * check-name: bitwise-typedef-composite-defer
 * check-command: sparse -std=gnu17 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-typedef-composite-defer.c:24:15: warning: incorrect type in argument 1 (different base types)
bitwise-typedef-composite-defer.c:24:15:    expected restricted be32
bitwise-typedef-composite-defer.c:24:15:    got int plain
bitwise-typedef-composite-defer.c:25:17: warning: incorrect type in argument 1 (different base types)
bitwise-typedef-composite-defer.c:25:17:    expected restricted be32
bitwise-typedef-composite-defer.c:25:17:    got int plain
bitwise-typedef-composite-defer.c:30:15: warning: incorrect type in argument 1 (different base types)
bitwise-typedef-composite-defer.c:30:15:    expected restricted be32
bitwise-typedef-composite-defer.c:30:15:    got int plain
bitwise-typedef-composite-defer.c:31:17: warning: incorrect type in argument 1 (different base types)
bitwise-typedef-composite-defer.c:31:17:    expected restricted be32
bitwise-typedef-composite-defer.c:31:17:    got int plain
bitwise-typedef-composite-defer.c:41:11: warning: incorrect type in argument 1 (different base types)
bitwise-typedef-composite-defer.c:41:11:    expected restricted be32 [usertype]
bitwise-typedef-composite-defer.c:41:11:    got int plain
bitwise-typedef-composite-defer.c:49:11: warning: incorrect type in argument 1 (different base types)
bitwise-typedef-composite-defer.c:49:11:    expected restricted be32 [usertype]
bitwise-typedef-composite-defer.c:49:11:    got int plain
bitwise-typedef-composite-defer.c:56:11: warning: incorrect type in argument 1 (different base types)
bitwise-typedef-composite-defer.c:56:11:    expected restricted be32 [usertype]
bitwise-typedef-composite-defer.c:56:11:    got int plain
 * check-error-end
 */
