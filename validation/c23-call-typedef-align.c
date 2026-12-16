typedef long long __attribute__((aligned(4))) a4;
typedef long long __attribute__((aligned(16))) a16;

a4 x4;
a4 fn4(void), comma_x4;
a16 fn16(void);
a4 (*fp4)(void);
a16 (*fp16)(void);
a4 (*fp4_arr[2])(void);
a4 *(*pfn4)(void);
a4 (*get_fp4(void))(void);
typeof(x4) fn_tx4(void);

a4 fn4_redecl(void);
a4 fn4_redecl(void)
{
	return 1;
}

void test(void)
{
	auto r4 = fn4();
	auto r16 = fn16();
	auto rf4 = fp4();
	auto rf16 = fp16();
	auto rarr4 = fp4_arr[0]();
	auto rgfp4 = get_fp4()();
	auto rtx4 = fn_tx4();
	auto rr4 = fn4_redecl();

	static_assert(_Alignof(r4) == 4, "auto fn4()");
	static_assert(_Alignof(typeof(fn4())) == 4, "typeof(fn4())");
	static_assert(_Alignof(fn4()) == 4, "_Alignof(fn4())");
	static_assert(_Alignof(r16) == 16, "auto fn16()");
	static_assert(_Alignof(typeof(fn16())) == 16, "typeof(fn16())");
	static_assert(_Alignof(fn16()) == 16, "_Alignof(fn16())");
	static_assert(_Alignof(rf4) == 4, "auto fp4()");
	static_assert(_Alignof(typeof(fp4())) == 4, "typeof(fp4())");
	static_assert(_Alignof(rf16) == 16, "auto fp16()");
	static_assert(_Alignof(typeof(fp16())) == 16, "typeof(fp16())");
	static_assert(_Alignof(rarr4) == 4, "auto fp4_arr[0]()");
	static_assert(_Alignof(*pfn4()) == 4, "*pfn4()");
	static_assert(_Alignof(pfn4()) == _Alignof(void *), "pfn4()");
	static_assert(_Alignof(rgfp4) == 4, "auto get_fp4()()");
	static_assert(_Alignof(rtx4) == 4, "auto fn_tx4()");
	static_assert(_Alignof(rr4) == 4, "auto fn4_redecl()");
	static_assert(_Alignof(comma_x4) == 4, "comma sibling var");
}

/*
 * check-name: c23-call-typedef-align
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
