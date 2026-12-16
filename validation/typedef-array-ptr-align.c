struct NormalF128 {
	_Float128 x;
};

typedef struct NormalF128 arr_fa4[4] __attribute__((aligned(4)));
typedef int arr_i32_a1[4] __attribute__((aligned(1)));

_Static_assert(_Alignof(arr_fa4) == 4, "arr_fa4");
_Static_assert(_Alignof(*(arr_fa4 *)0) == 4, "*arr_fa4");
_Static_assert(_Alignof((*(arr_fa4 *)0)[0]) == 16, "(*arr_fa4)[0]");
_Static_assert(_Alignof(*(typeof(arr_fa4) *)0) == 4, "*typeof(arr_fa4)");
_Static_assert(_Alignof(*(arr_i32_a1 *)0) == 1, "*arr_i32_a1");
_Static_assert(_Alignof((*(arr_i32_a1 *)0)[0]) == 4, "(*arr_i32_a1)[0]");

/*
 * check-name: typedef-array-ptr-align
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
