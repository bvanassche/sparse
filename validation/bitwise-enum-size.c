#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

/*
 * An enum has not yet been examined when a bitwise typedef of that enum
 * is parsed. The bitwise type must nevertheless have the size, the
 * alignment and the signedness of the enum.
 */
enum e { A = -1, B = 2 };
typedef enum e __bitwise be;

struct s {
	char c;
	be v;
};

static be arr[3];

_Static_assert(sizeof(be) == sizeof(enum e), "size");
_Static_assert(_Alignof(be) == _Alignof(enum e), "alignment");
_Static_assert(sizeof(struct s) == 2 * sizeof(enum e), "struct size");
_Static_assert(sizeof(arr) == 3 * sizeof(enum e), "array size");

static long extend(be x)
{
	return (__force long)x;
}

/*
 * check-name: bitwise-enum-size
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: sext\\.64
 * check-output-excludes: zext
 */
