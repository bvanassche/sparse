/*
 * Deferred duplicate checks in -include preambles must not freeze pre-definition
 * alignment on forward-declared C23 fixed-type enums (including struct/union,
 * bitfield, nested struct, and bitwise typedef wrappers) when the later
 * definition adds __attribute__((aligned(N))), nor emit duplicate
 * element-alignment diagnostics.
 */
enum ef : unsigned char {
	EF_A = 1,
} __attribute__((aligned(16)));

_Static_assert(_Alignof(enum ef) == 16, "tag align");
_Static_assert(_Alignof(evf) == 16, "var align");
_Static_assert(_Alignof(ef_arr) == 16, "arr align");
_Static_assert(_Alignof(tevf) == 16, "typedef var align");
_Static_assert(_Alignof(evf2) == 16, "typeof var align");

_Static_assert(_Alignof(struct box) == 16, "box align");
_Static_assert(sizeof(struct box) == 32, "box size");
_Static_assert(__builtin_offsetof(struct box, v) == 16, "box offset");
_Static_assert(_Alignof(gb) == 16, "gb align");
_Static_assert(_Alignof(*gp) == 16, "gp align");

_Static_assert(_Alignof(union ubox) == 16, "ubox align");
_Static_assert(sizeof(union ubox) == 16, "ubox size");
_Static_assert(_Alignof(gu) == 16, "gu align");

_Static_assert(_Alignof(struct box_arr) == 16, "box_arr align");
_Static_assert(_Alignof(gba) == 16, "gba align");

_Static_assert(_Alignof(struct box_bf) == 16, "box_bf align");
_Static_assert(sizeof(struct box_bf) == 32, "box_bf size");
_Static_assert(_Alignof(gbf) == 16, "gbf align");

_Static_assert(_Alignof(struct box_outer) == 16, "box_outer align");
_Static_assert(sizeof(struct box_outer) == 48, "box_outer size");
_Static_assert(_Alignof(go) == 16, "go align");

_Static_assert(_Alignof(bef) == 16, "bitwise align");
_Static_assert(_Alignof(bevf) == 16, "bitwise var align");
_Static_assert(_Alignof(bef32) == 32, "bitwise aligned32");

static aef_opaque bad_arr[2];

int use_bad_arr(void)
{
	return sizeof(bad_arr) + _Alignof(bad_arr) + bad_arr[0] + bad_arr[1];
}

/*
 * check-name: extern-redecl-include-c23-enum
 * check-command: sparse -m64 -std=gnu23 -Wno-decl -include ./extern-redecl-include-c23-enum.inc $file
 *
 * check-error-start
extern-redecl-include-c23-enum.c: note: in included file (through builtin):
./extern-redecl-include-c23-enum.inc:5:22: error: size of array element is not a multiple of its alignment
./extern-redecl-include-c23-enum.inc:31:18: error: size of array element is not a multiple of its alignment
extern-redecl-include-c23-enum.c:43:26: error: size of array element is not a multiple of its alignment
 * check-error-end
 */
