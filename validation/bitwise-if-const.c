typedef unsigned short __u16;
typedef unsigned int __u32;
typedef __u16 __attribute__((bitwise)) __le16;
typedef __u32 __attribute__((bitwise)) __le32;

static void test_if_sizeof(int x)
{
	if (sizeof(char) == 4) {
		(void)(__le32)x;
	} else {
		(void)(__le16)x;
	}

	if (sizeof(int) == 4)
		(void)(__le32)x;
	else
		(void)(__le16)x;
}

static void test_if_cond_warn_still_fires(int x)
{
	if ((__le32)x)
		(void)(__le16)x;
	else
		(void)(__le32)0;
}

static void test_if_goto_label_disables_suppression(int x, int cond)
{
	if (cond)
		goto target;

	if (0) {
target:
		(void)(__le32)x;
	}
}

static void test_if_float_and_ptr(int x)
{
	if (0.0)
		(void)(__le32)x;
	if ((void *)0)
		(void)(__le16)x;
}

static void test_if_mutable_loop_var(int x, int n)
{
	int is_first = 1;

	do {
		if (is_first)
			is_first = 0;
		else
			(void)(__le32)x;
	} while (n--);
}

static void test_if_mutable_goto_backedge(int x)
{
	int flag = 1;

again:
	if (flag) {
		(void)(__le16)x;
		flag = 0;
		goto again;
	} else {
		(void)(__le32)x;
	}
}

static void test_if_const_local(int x, int n)
{
	const int always_zero = 0;
	int mut = 1;
	const int copy = mut;

	if (always_zero)
		(void)(__le32)x;

	do {
		if (copy)
			(void)(__le16)x;
		else
			(void)(__le32)x;
		mut = 0;
	} while (n--);
}

static void test_if_duff_cases(int c, int x)
{
	switch (c) {
	if (0) {
	case 1:
		(void)(__le32)x;
	}
	}

	switch (c) {
	if (1) {
		(void)0;
	} else {
	case 2:
		(void)(__le32)x;
	}
	}

	switch (1) {
	if (0) {
	case 1:
		(void)(__le32)x;
	}
	}

	if (0)
		(void)({ (void)(__le32)x; 0; });

	if (0) {
		switch (c) {
		case 1:
			(void)(__le32)x;
		}
	}
}

/*
 * check-name: dead branch warning suppression in constant if
 * check-command: sparse -Wbitwise $file
 * check-error-start
bitwise-if-const.c:11:24: warning: cast to restricted __le16
bitwise-if-const.c:15:24: warning: cast to restricted __le32
bitwise-if-const.c:22:14: warning: cast to restricted __le32
bitwise-if-const.c:23:24: warning: cast to restricted __le16
bitwise-if-const.c:35:24: warning: cast to restricted __le32
bitwise-if-const.c:55:32: warning: cast to restricted __le32
bitwise-if-const.c:65:24: warning: cast to restricted __le16
bitwise-if-const.c:69:24: warning: cast to restricted __le32
bitwise-if-const.c:84:32: warning: cast to restricted __le16
bitwise-if-const.c:86:32: warning: cast to restricted __le32
bitwise-if-const.c:96:24: warning: cast to restricted __le32
bitwise-if-const.c:105:24: warning: cast to restricted __le32
bitwise-if-const.c:112:24: warning: cast to restricted __le32
 * check-error-end
 */
