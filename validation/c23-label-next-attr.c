/*
 * handle_label_attributes() must consume only GNU __attribute__((...))
 * after a label so C23 [[...]] attributes apply to the following
 * declaration or statement.
 */
static int test_label_c23_attr(int c)
{
	if (c < 0)
		goto lbl1;
	switch (c) {
	case 0:
		if (c)
			goto lbl_sw;
	lbl_sw:
		[[fallthrough]];
	case 1:
		return 1;
	default:
		break;
	}

lbl1: [[gnu::aligned(16)]] int x = 1;
	_Static_assert(_Alignof(x) == 16, "x aligned");

	if (!x)
		goto lbl2;
lbl2: __attribute__((unused)) [[gnu::aligned(32)]] int y = 2;
	_Static_assert(_Alignof(y) == 32, "y aligned");

	if (!y)
		goto lbl3;
[[maybe_unused]] lbl3: [[gnu::aligned(16)]] int z = 3;
	_Static_assert(_Alignof(z) == 16, "z aligned");

	return x + y + z;
}

/*
 * check-name: c23-label-next-attr
 * check-command: sparse -std=c23 -Wno-decl $file
 */
