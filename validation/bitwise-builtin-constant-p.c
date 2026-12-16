typedef unsigned short __u16;
typedef unsigned int __u32;
typedef __u16 __attribute__((bitwise)) __le16;
typedef __u32 __attribute__((bitwise)) __le32;

int side_fx(void);

static inline void inline_bcp(int x, int y)
{
	if (__builtin_constant_p(x))
		(void)(__le32)y;
	else
		(void)(__le16)y;
}

static void caller(int y)
{
	int a = 42;
	int z = 0;

	inline_bcp(42, y);

	if (__builtin_constant_p(a))
		(void)(__le32)y;
	else
		(void)(__le16)y;

	switch (__builtin_constant_p(a)) {
	case 1:
		(void)(__le32)y;
		break;
	case 0:
		(void)(__le16)y;
		break;
	}

	if (__builtin_constant_p((int [1]){ 42 }))
		(void)(__le32)y;

	if (__builtin_constant_p(42))
		(void)(__le32)y;
	else
		(void)(__le16)y;

	if (__builtin_safe_p(z ? side_fx() : 1))
		(void)(__le32)y;
	else
		(void)(__le16)y;

	if (__builtin_safe_p(42))
		(void)(__le32)y;
	else
		(void)(__le16)y;
}

/*
 * check-name: constant-probe builtins in dead-branch suppression
 * check-command: sparse -Wbitwise -Wno-decl $file
 * check-error-start
bitwise-builtin-constant-p.c:24:24: warning: cast to restricted __le32
bitwise-builtin-constant-p.c:26:24: warning: cast to restricted __le16
bitwise-builtin-constant-p.c:30:24: warning: cast to restricted __le32
bitwise-builtin-constant-p.c:33:24: warning: cast to restricted __le16
bitwise-builtin-constant-p.c:38:24: warning: cast to restricted __le32
bitwise-builtin-constant-p.c:41:24: warning: cast to restricted __le32
bitwise-builtin-constant-p.c:46:24: warning: cast to restricted __le32
bitwise-builtin-constant-p.c:48:24: warning: cast to restricted __le16
bitwise-builtin-constant-p.c:51:24: warning: cast to restricted __le32
bitwise-builtin-constant-p.c:11:24: warning: cast to restricted __le32
bitwise-builtin-constant-p.c:13:24: warning: cast to restricted __le16
 * check-error-end
 */
