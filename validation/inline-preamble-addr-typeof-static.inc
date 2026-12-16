#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct sf;

typedef typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf, address_space),
	(be32)0, (int)0)) proto_t;

static proto_t h_decl(void);

static inline proto_t h_wrap(void)
{
	return h_decl();
}

static proto_t h_decl(void)
{
	return (int)1;
}

static inline typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf, address_space),
	(be32)0, (int)0)) h_late(void);

static inline typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf, address_space),
	(be32)0, (int)0)) h_late(void)
{
	return (int)2;
}

static inline typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf, address_space),
	(be32)0, (int)0)) h_late(void);
