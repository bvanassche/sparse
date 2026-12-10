struct never;
union unever;
enum enever;
typedef struct never never_t;

struct never s_never;
union unever u_never;
enum enever e_never;
never_t t_never;
static struct never static_never;

/* Only the last tentative definition of an object is reported. */
struct never s_twice;
struct never s_twice;

/* Arrays of a never completed type. */
struct never a_never[2];
never_t a2_never[2][3];

/* No definition: not a tentative definition. */
extern struct never ext_never;

/* Completing the type later in the translation unit is fine. */
struct later;
struct later s_later;
static struct later static_later;
extern struct later ext_later;
struct later ext_later;
struct later { int x; };

/* Pointers to and functions returning incomplete types are fine. */
struct never *p_never;
struct never *ap_never[2];
struct never f_never(void);

static int use(void)
{
	return s_later.x + static_later.x + ext_later.x;
}

/*
 * check-name: tentative-incomplete
 * check-description: A tentative definition whose type is never completed
 *	in the translation unit has an unknown storage size (C11 6.9.2p2,
 *	6.7p7). Each translation unit is checked separately.
 * check-command: sparse -Wno-decl $file $file
 *
 * check-error-start
tentative-incomplete.c:6:14: error: storage size of 's_never' isn't known
tentative-incomplete.c:7:14: error: storage size of 'u_never' isn't known
tentative-incomplete.c:8:13: error: storage size of 'e_never' isn't known
tentative-incomplete.c:9:9: error: storage size of 't_never' isn't known
tentative-incomplete.c:10:21: error: storage size of 'static_never' isn't known
tentative-incomplete.c:14:14: error: storage size of 's_twice' isn't known
tentative-incomplete.c:17:14: error: storage size of 'a_never' isn't known
tentative-incomplete.c:18:9: error: storage size of 'a2_never' isn't known
tentative-incomplete.c:6:14: error: storage size of 's_never' isn't known
tentative-incomplete.c:7:14: error: storage size of 'u_never' isn't known
tentative-incomplete.c:8:13: error: storage size of 'e_never' isn't known
tentative-incomplete.c:9:9: error: storage size of 't_never' isn't known
tentative-incomplete.c:10:21: error: storage size of 'static_never' isn't known
tentative-incomplete.c:14:14: error: storage size of 's_twice' isn't known
tentative-incomplete.c:17:14: error: storage size of 'a_never' isn't known
tentative-incomplete.c:18:9: error: storage size of 'a2_never' isn't known
 * check-error-end
 */
