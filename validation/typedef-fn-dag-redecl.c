typedef void F0();
typedef F0 *P0;
typedef void F1(P0, P0); typedef F1 *P1;
typedef void F2(P1, P1); typedef F2 *P2;
typedef void F3(P2, P2); typedef F3 *P3;
typedef void F4(P3, P3); typedef F4 *P4;
typedef void F5(P4, P4); typedef F5 *P5;
typedef void F6(P5, P5); typedef F6 *P6;
typedef void F7(P6, P6); typedef F7 *P7;
typedef void F8(P7, P7); typedef F8 *P8;
typedef void F9(P8, P8); typedef F9 *P9;
typedef void F10(P9, P9); typedef F10 *P10;
typedef void F11(P10, P10); typedef F11 *P11;
typedef void F12(P11, P11); typedef F12 *P12;
typedef void F13(P12, P12); typedef F13 *P13;
typedef void F14(P13, P13); typedef F14 *P14;
typedef void F15(P14, P14); typedef F15 *P15;
typedef void F16(P15, P15); typedef F16 *P16;
typedef void F17(P16, P16); typedef F17 *P17;
typedef void F18(P17, P17); typedef F18 *P18;
typedef void F19(P18, P18); typedef F19 *P19;
typedef void F20(P19, P19); typedef F20 *P20;
typedef void F21(P20, P20); typedef F21 *P21;
typedef void F22(P21, P21); typedef F22 *P22;
typedef void F23(P22, P22); typedef F23 *P23;
typedef void F24(P23, P23); typedef F24 *P24;

typedef void F0(int);

extern void good_fn(int x);
extern void bad_fn(void);

static void test(P24 f, P0 p)
{
	(void)f;
	p = good_fn;
	p = bad_fn;
	(void)p;
}

/*
 * check-name: typedef-fn-dag-redecl
 * check-command: sparse -std=gnu17 -Wno-decl $file
 *
 * check-error-start
typedef-fn-dag-redecl.c:37:11: warning: incorrect type in assignment (different argument counts)
typedef-fn-dag-redecl.c:37:11:    expected void ( [usertype] *[assigned] [usertype] p )( ... )
typedef-fn-dag-redecl.c:37:11:    got void ( * )( ... )
 * check-error-end
 */
