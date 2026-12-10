/*
 * Fouled bitwise types represent integer-promoted signed int values, so their
 * alignment must be _Alignof(int) rather than the pre-promotion bitwise type's
 * alignment (neither smaller alignment such as unsigned short nor larger
 * alignment such as an over-aligned fixed-type enum).
 */
typedef unsigned short __attribute__((bitwise)) be16;
typedef typeof(~((be16)0)) fouled_be16;

_Static_assert(sizeof(fouled_be16) == sizeof(int), "fouled_be16 size");
_Static_assert(_Alignof(fouled_be16) == _Alignof(int), "fouled_be16 align");

struct s_be16 {
	char c;
	fouled_be16 f;
};
_Static_assert(__builtin_offsetof(struct s_be16, f) == _Alignof(int),
	       "fouled_be16 struct offset");

enum e_u8 : unsigned char;
typedef enum e_u8 __attribute__((bitwise)) be_u8;
enum e_u8 : unsigned char { EU8_A = 1 } __attribute__((aligned(8)));
typedef typeof(~((be_u8)0)) fouled_u8;

static fouled_u8 arr_u8[2];

_Static_assert(sizeof(fouled_u8) == sizeof(int), "fouled_u8 size");
_Static_assert(_Alignof(fouled_u8) == _Alignof(int), "fouled_u8 align");
_Static_assert(sizeof(arr_u8) == 2 * sizeof(int), "arr_u8 size");

int use_arr(void)
{
	return (int)(_Alignof(fouled_u8) + sizeof(arr_u8));
}

/*
 * check-name: bitwise-fouled-align
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
