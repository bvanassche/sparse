/*
 * Types referencing undefined tags (including valid C23 forward-declared
 * fixed-underlying-type enums as well as incomplete structs/unions/enums)
 * must be memoized per tag-definition generation so examining a DAG of
 * composite types stays O(N) instead of O(2^N), while still re-examining
 * when a referenced tag later completes with attributes such as aligned(N).
 */
enum opaque_e : unsigned char;
enum late_e : unsigned char;
struct incomplete_s;

typedef enum opaque_e __attribute__((bitwise)) be_opaque_e;

#define MAKE_DAG(pfx, ...) \
	union pfx##0 { __VA_ARGS__ }; \
	union pfx##1 { union pfx##0 a, b; }; \
	union pfx##2 { union pfx##1 a, b; }; \
	union pfx##3 { union pfx##2 a, b; }; \
	union pfx##4 { union pfx##3 a, b; }; \
	union pfx##5 { union pfx##4 a, b; }; \
	union pfx##6 { union pfx##5 a, b; }; \
	union pfx##7 { union pfx##6 a, b; }; \
	union pfx##8 { union pfx##7 a, b; }; \
	union pfx##9 { union pfx##8 a, b; }; \
	union pfx##10 { union pfx##9 a, b; }; \
	union pfx##11 { union pfx##10 a, b; }; \
	union pfx##12 { union pfx##11 a, b; }; \
	union pfx##13 { union pfx##12 a, b; }; \
	union pfx##14 { union pfx##13 a, b; }; \
	union pfx##15 { union pfx##14 a, b; }; \
	union pfx##16 { union pfx##15 a, b; }; \
	union pfx##17 { union pfx##16 a, b; }; \
	union pfx##18 { union pfx##17 a, b; }; \
	union pfx##19 { union pfx##18 a, b; }; \
	union pfx##20 { union pfx##19 a, b; }; \
	union pfx##21 { union pfx##20 a, b; }; \
	union pfx##22 { union pfx##21 a, b; }; \
	union pfx##23 { union pfx##22 a, b; }; \
	union pfx##24 { union pfx##23 a, b; }; \
	union pfx##25 { union pfx##24 a, b; }; \
	union pfx##26 { union pfx##25 a, b; }; \
	union pfx##27 { union pfx##26 a, b; }; \
	union pfx##28 { union pfx##27 a, b; }; \
	union pfx##29 { union pfx##28 a, b; }; \
	union pfx##30 { union pfx##29 a, b; }; \
	struct pfx##_wrap { union pfx##30 a, b; }

MAKE_DAG(e_, enum opaque_e a, b;);
MAKE_DAG(bf_, enum opaque_e a : 4, b : 4;);
MAKE_DAG(arr_, enum opaque_e a[2], b[2];);
MAKE_DAG(bw_, be_opaque_e a, b;);
MAKE_DAG(late_, enum late_e a, b;);
MAKE_DAG(inc_, struct incomplete_s a, b;);

enum {
	PRE_LATE_ALIGN = _Alignof(struct late__wrap),
	PRE_LATE_SIZE = sizeof(struct late__wrap),
};
_Static_assert(PRE_LATE_ALIGN == 1, "pre late align");
_Static_assert(PRE_LATE_SIZE == 2, "pre late size");

enum late_e : unsigned char { LATE_A = 1 } __attribute__((aligned(16)));

_Static_assert(_Alignof(struct late__wrap) == 16, "post late align");
_Static_assert(sizeof(struct late__wrap) == 32, "post late size");
_Static_assert(sizeof(struct e__wrap) == 2, "opaque enum wrap size");
_Static_assert(sizeof(struct bf__wrap) == 2, "bitfield wrap size");
_Static_assert(sizeof(struct arr__wrap) == 4, "array wrap size");
_Static_assert(sizeof(struct bw__wrap) == 2, "bitwise wrap size");

static struct e__wrap g_e;
static struct inc__wrap g_inc;

unsigned long check_sizes(void)
{
	return sizeof(g_e) + sizeof(g_inc);
}

/*
 * check-name: reexam-tag-dag
 * check-command: sparse -std=gnu23 -Wno-decl $file
 * check-timeout: 5
 */
