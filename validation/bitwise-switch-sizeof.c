typedef unsigned short __u16;
typedef unsigned int __u32;
typedef __u16 __attribute__((bitwise)) __le16;
typedef __u32 __attribute__((bitwise)) __le32;
#define __force __attribute__((force))

#define le16_to_cpu(x) ((__force __u16)(__le16)(x))
#define le32_to_cpu(x) ((__force __u32)(__le32)(x))

#define leXX_to_cpu(t, r)				\
({							\
	typeof(t) __v;					\
	switch (sizeof(t)) {				\
	case 4:						\
		__v = le32_to_cpu(r);			\
		break;					\
	case 2:						\
		__v = le16_to_cpu(r);			\
		break;					\
	case 1:						\
		__v = r;				\
		break;					\
	default:					\
		__v = 0;				\
		break;					\
	}						\
	__v;						\
})

static int test_insn_sizes(unsigned char u8, __u16 u16, __u32 u32,
			   unsigned char raw1, __u16 raw2, int raw4)
{
	int res = 0;

	res += leXX_to_cpu(u8, raw1);
	res += leXX_to_cpu(u16, raw2);
	res += leXX_to_cpu(u32, raw4);
	return res;
}

static void test_default_suppressed_and_live(int x)
{
	switch (sizeof(int)) {
	case 4:
		break;
	default:
		(void)(__le32)x;
	}

	switch (sizeof(int)) {
	case 8:
		(void)(__le32)x;
		break;
	default:
		(void)(__le16)x;
	}
}

static void test_fallthrough_and_block_break(int x, int cond)
{
	switch (sizeof(int)) {
	case 4:
	case 2:
		(void)(__le32)x;
		break;
	default:
		(void)(__le16)x;
		break;
	}

	switch (sizeof(char)) {
	case 1:
		if (cond)
			break;
	case 2:
		(void)(__le16)x;
		break;
	}

	switch (sizeof(char)) {
	case 1: {
		break;
	}
	case 2:
		(void)(__le32)x;
		break;
	}
}

static void test_goto_label_disables_suppression(int x, int cond)
{
	if (cond)
		goto target;

	switch (sizeof(char)) {
	case 2:
target:
		(void)(__le32)x;
		break;
	case 1:
		break;
	}
}

static int test_top_decl_in_switch(void)
{
	switch (sizeof(int)) {
		__le32 d = 1;
	case 4:
		return (__force int)d;
	}
	return 0;
}

static void test_ranges_and_signedness(int x)
{
	switch (sizeof(int)) {
	case 5 ... 8:
		(void)(__le32)x;
		break;
	case 1 ... 4:
		(void)(__le16)x;
		break;
	}

	switch ((unsigned int)4) {
	case -1:
		(void)(__le32)x;
		break;
	case 4:
		break;
	}
}

static void test_mutable_loop_switch(int x)
{
	int state = 0;

	do {
		switch (state) {
		case 0:
			state = 1;
			break;
		case 1:
			(void)(__le32)x;
			state = 2;
			break;
		}
	} while (state < 2);
}

static void test_braceless_switch(int x)
{
	switch (sizeof(int))
	case 2:
		(void)(__le32)x;

	switch (sizeof(int))
	case 2:
	case 4:
		(void)(__le16)x;
}

static _Noreturn void test_noreturn_die(void)
{
	__builtin_unreachable();
}

static void (* __attribute__((noreturn)) test_noreturn_fp)(void);

static void test_exits_and_compound(int x, int cond)
{
	switch (sizeof(int)) {
	case 4:
		__builtin_unreachable();
	case 2:
		(void)(__le32)x;
	}

	switch (sizeof(int)) {
	case 4:
		test_noreturn_die();
	case 2:
		(void)(__le32)x;
	}

	switch (sizeof(int)) {
	case 4:
		(void)test_noreturn_fp();
	case 2:
		(void)(__le32)x;
	}

	switch (sizeof(int)) {
	case 4: {
		if (cond)
			return;
		else
			break;
		(void)(__le32)x;
	}
	case 2:
		(void)(__le16)x;
	}
}

/*
 * check-name: dead branch warning suppression in constant switch
 * check-command: sparse -Wbitwise $file
 * check-error-start
bitwise-switch-sizeof.c:36:16: warning: cast to restricted __le16
bitwise-switch-sizeof.c:37:16: warning: cast to restricted __le32
bitwise-switch-sizeof.c:55:24: warning: cast to restricted __le16
bitwise-switch-sizeof.c:64:24: warning: cast to restricted __le32
bitwise-switch-sizeof.c:76:24: warning: cast to restricted __le16
bitwise-switch-sizeof.c:98:24: warning: cast to restricted __le32
bitwise-switch-sizeof.c:108:28: warning: incorrect type in initializer (different base types)
bitwise-switch-sizeof.c:108:28:    expected restricted __le32 [usertype] d
bitwise-switch-sizeof.c:108:28:    got int
bitwise-switch-sizeof.c:122:24: warning: cast to restricted __le16
bitwise-switch-sizeof.c:145:32: warning: cast to restricted __le32
bitwise-switch-sizeof.c:161:24: warning: cast to restricted __le16
 * check-error-end
 */
