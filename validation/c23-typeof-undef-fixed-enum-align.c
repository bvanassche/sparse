/*
 * typeof(T) and typeof_unqual(T) over undefined C23 fixed-type enums (directly
 * or wrapped in bitwise typedefs, arrays, or structs) must not prematurely
 * lock typedef_alignment to the underlying integer alignment before a later
 * aligned() redeclaration or definition updates the enum's alignment.
 */
enum E1 : unsigned char;
typedef enum E1 my_e1;
typedef typeof(enum E1) te1_type;
typedef typeof_unqual(const enum E1) tu1_type;
typedef enum E1 __attribute__((bitwise)) bw_e1;
typedef typeof(bw_e1) tbw1_type;
struct Box1 {
	enum E1 e;
};
typedef typeof(struct Box1) tbox1_type;
typeof(enum E1) v1;

enum __attribute__((aligned(16))) E1 : unsigned char {
	E1_A = 1,
};

_Static_assert(_Alignof(enum E1) == 16, "E1 align");
_Static_assert(_Alignof(my_e1) == 16, "my_e1 align");
_Static_assert(_Alignof(te1_type) == 16, "te1_type align");
_Static_assert(_Alignof(tu1_type) == 16, "tu1_type align");
_Static_assert(_Alignof(tbw1_type) == 16, "tbw1_type align");
_Static_assert(_Alignof(tbox1_type) == 16, "tbox1_type align");
_Static_assert(_Alignof(v1) == 16, "v1 align");

enum E2 : unsigned char;
typedef typeof(enum E2) te2_type;
typedef typeof_unqual(const enum E2) tu2_type;
typedef enum E2 __attribute__((bitwise)) bw_e2;
typedef typeof(bw_e2) tbw2_type;
struct Box2 {
	enum E2 e;
};
typedef typeof(struct Box2) tbox2_type;
typeof(enum E2) v2;

_Static_assert(_Alignof(te2_type) == 1, "E2 before aligned");

enum __attribute__((aligned(16))) E2 : unsigned char;

_Static_assert(_Alignof(enum E2) == 16, "E2 align");
_Static_assert(_Alignof(te2_type) == 16, "te2_type align");
_Static_assert(_Alignof(tu2_type) == 16, "tu2_type align");
_Static_assert(_Alignof(tbw2_type) == 16, "tbw2_type align");
_Static_assert(_Alignof(tbox2_type) == 16, "tbox2_type align");
_Static_assert(_Alignof(v2) == 16, "v2 align");

/*
 * check-name: c23-typeof-undef-fixed-enum-align
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
