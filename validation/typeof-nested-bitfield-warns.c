/*
 * Bitfields declared via deferred nested typeof(type-name) must still report
 * -Wdefault-bitfield-sign and -Wone-bit-signed-bitfield (both instantiated
 * and uninstantiated at file scope), and resolved typeof typedefs must not
 * spuriously warn on enums or duplicate warnings/errors on ints.
 */
static inline int h_inl(void)
{
	return 0;
}

enum bf_signed_e { BFE_NEG = -1, BFE_POS = 1 };
static inline enum bf_signed_e h_enum_inl(void)
{
	return BFE_NEG;
}

/* Placed before any error so has_error cannot mask warnings */
typedef typeof(typeof(h_enum_inl())) my_bf_enum_t;
enum { BF_SZ_E = sizeof(my_bf_enum_t) };
struct s_bf_enum_res {
	my_bf_enum_t be : 3;
};
struct s_bf_enum_res g_bf_enum_res;

typedef typeof(typeof(h_inl())) my_bf_int_t;
enum { BF_SZ_I = sizeof(my_bf_int_t) };
struct s_bf_int_res_w {
	my_bf_int_t bi3 : 3;
};
struct s_bf_int_res_w g_bf_int_res_w;

/* Address-taken static inline bitfield must warn once, not twice */
static inline int warn_inl_bf_once(void)
{
	struct s_inl_bf {
		typeof(typeof((void)&h_inl, 1)) a : 2;
	} s;
	return (int)sizeof(s);
}
static void *p_warn_inl_bf_once = &warn_inl_bf_once;

struct s_bf_int_res_e {
	my_bf_int_t bi1 : 1;
};
struct s_bf_int_res_e g_bf_int_res_e;

struct s_warn_inst {
	typeof(typeof(h_inl())) b2 : 3;
};
struct s_warn_inst g_warn_inst;

struct s_err_inst {
	typeof(typeof(h_inl())) b1 : 1;
};
struct s_err_inst g_err_inst;

struct s_warn_uninst {
	typeof(typeof(h_inl())) b2 : 3;
};

struct s_err_uninst {
	typeof(typeof(h_inl())) b1 : 1;
};

/*
 * check-name: typeof-nested-bitfield-warns
 * check-command: sparse -std=gnu23 -Wno-decl -Wone-bit-signed-bitfield -Wdefault-bitfield-sign $file
 *
 * check-error-start
typeof-nested-bitfield-warns.c:29:28: warning: dubious bitfield without explicit `signed' or `unsigned'
typeof-nested-bitfield-warns.c:44:28: error: dubious one-bit signed bitfield
typeof-nested-bitfield-warns.c:49:39: warning: dubious bitfield without explicit `signed' or `unsigned'
typeof-nested-bitfield-warns.c:54:39: error: dubious one-bit signed bitfield
typeof-nested-bitfield-warns.c:37:54: warning: dubious bitfield without explicit `signed' or `unsigned'
typeof-nested-bitfield-warns.c:59:39: warning: dubious bitfield without explicit `signed' or `unsigned'
typeof-nested-bitfield-warns.c:63:39: error: dubious one-bit signed bitfield
 * check-error-end
 */
