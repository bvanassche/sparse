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

/*
 * An unexamined enum with an alignment attribute smaller than its natural
 * alignment must still propagate its final alignment to a bitwise typedef.
 */
enum e_al2 { E2 = 1 } __attribute__((aligned(2)));
typedef enum e_al2 te_al2;
typedef enum e_al2 __bitwise be_al2;

_Static_assert(sizeof(be_al2) == sizeof(enum e_al2), "al2 size");
_Static_assert(_Alignof(be_al2) == _Alignof(enum e_al2), "al2 alignment");
_Static_assert(_Alignof(be_al2) == _Alignof(te_al2), "al2 typedef alignment");

enum e_al4 { E4 = 1ULL << 40 } __attribute__((aligned(4)));
typedef enum e_al4 te_al4;
typedef enum e_al4 __bitwise be_al4;

_Static_assert(sizeof(be_al4) == sizeof(enum e_al4), "al4 size");
_Static_assert(_Alignof(be_al4) == _Alignof(enum e_al4), "al4 alignment");
_Static_assert(_Alignof(be_al4) == _Alignof(te_al4), "al4 typedef alignment");

static long long extend(be x)
{
	return (__force long long)x;
}

enum e64 { E64 = 1ULL << 40 };
typedef enum e64 __bitwise be64;

_Static_assert(sizeof(be64) == sizeof(enum e64), "64-bit bitwise enum size");
_Static_assert(_Alignof(be64) == _Alignof(enum e64), "64-bit bitwise enum align");

static be64 or64(be64 a, be64 b)
{
	return a | b;
}

/*
 * check-name: bitwise-enum-size
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: sext\\.64
 * check-output-excludes: zext
 */
