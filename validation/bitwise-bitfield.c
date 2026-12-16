#define __bitwise __attribute__((bitwise))

struct s_bf {
	unsigned int ok1 : 3;
	unsigned int a [[gnu::bitwise]] : 3;
	unsigned int b : 3 __bitwise;
	unsigned int (__bitwise m) : 3;
	typeof(0u) c [[gnu::bitwise]] : 3;
	typeof(0u) d : 3 __bitwise;
	typeof(1.0) e [[gnu::bitwise]] : 3;
	typeof(1.0) f : 3 __bitwise;
	unsigned int : 3 __bitwise;
	unsigned int g : 3, h : 3 __bitwise;
	unsigned int i [[gnu::bitwise]] : 3, j : 3;
};

static inline int unused_bf_attr(void)
{
	struct local_bf {
		typeof(0u) la [[gnu::bitwise]] : 3;
		typeof(0u) lb : 3 __bitwise;
	} x;
	return (int)sizeof(x);
}

/*
 * check-name: bitwise-bitfield
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-bitfield.c:5:41: error: invalid bitfield specifier for type restricted unsigned int.
bitwise-bitfield.c:6:37: error: invalid bitfield specifier for type restricted unsigned int.
bitwise-bitfield.c:7:36: error: invalid bitfield specifier for type restricted unsigned int.
bitwise-bitfield.c:12:35: error: invalid bitfield specifier for type restricted unsigned int.
bitwise-bitfield.c:13:44: error: invalid bitfield specifier for type restricted unsigned int.
bitwise-bitfield.c:14:41: error: invalid bitfield specifier for type restricted unsigned int.
bitwise-bitfield.c:8:39: error: invalid bitfield specifier for type restricted unsigned int.
bitwise-bitfield.c:9:22: error: invalid bitfield specifier for type restricted unsigned int.
bitwise-bitfield.c:10:40: error: invalid modifier
bitwise-bitfield.c:11:36: error: invalid modifier
bitwise-bitfield.c:20:48: error: invalid bitfield specifier for type restricted unsigned int.
bitwise-bitfield.c:21:31: error: invalid bitfield specifier for type restricted unsigned int.
 * check-error-end
 */
