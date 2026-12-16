enum E_OVF1 : unsigned __int128 {
	OU1 = ~((unsigned __int128)0),
	OU2,
};

enum E_OVF2 : __int128 {
	OS_MAX = ~((__int128)1 << 127),
	OS_OVER,
};

enum E_U_NEG : unsigned __int128 {
	UN1 = -1,
	UN2 = -((__int128)1 << 100),
};

enum E_S_BIG : __int128 {
	ST1 = ((unsigned __int128)1 << 127),
	ST2 = ~((unsigned __int128)0),
	ST3,
};

enum E_UNFIX_BIG {
	UB1 = ((__int128)1 << 100),
	UB2,
};

/*
 * check-name: c23-enum-int128-error
 * check-command: sparse -m64 -std=c23 -Wno-decl $file
 *
 * check-error-start
c23-enum-int128-error.c:3:9: error: enumerator value outside the range of underlying type
c23-enum-int128-error.c:8:9: error: enumerator value outside the range of underlying type
c23-enum-int128-error.c:12:9: error: enumerator value outside the range of underlying type
c23-enum-int128-error.c:13:9: error: enumerator value outside the range of underlying type
c23-enum-int128-error.c:17:9: error: enumerator value outside the range of underlying type
c23-enum-int128-error.c:18:9: error: enumerator value outside the range of underlying type
c23-enum-int128-error.c:19:9: error: enumerator value outside the range of underlying type
c23-enum-int128-error.c:23:9: error: enumerator value for 'UB1' overflows
c23-enum-int128-error.c:24:9: error: enumerator value for 'UB2' overflows
 * check-error-end
 */
