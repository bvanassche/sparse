/*
 * deferred_typedef_is_compatible() must disable filter_members so probing a
 * redeclared typeof() typedef does not poison no_clone_top and examine a
 * shared unexamined tag under suppress_errors.
 */
struct Bad {
	int b : 65;
};

struct Holder {
	struct Bad (*p)[2];
};

enum { EXAM_HOLDER = sizeof(struct Holder) };

typedef typeof(((struct Holder *)0)->p[0], *(struct Holder *)0) td_t;
typedef struct Holder td_t;

int trigger_after(void)
{
	return (int)sizeof(struct Bad);
}

/*
 * check-name: probe-deferred-typedef-filter-members
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
probe-deferred-typedef-filter-members.c:7:15: error: bitfield 'b' is wider (65) than its type (int)
 * check-error-end
 */
