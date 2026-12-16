/*
 * Readonly probe member filtering (filter_members) must not skip unmentioned
 * pointer members on brace-elided designated initializers (.sub = ...,
 * [0] = ...), transparent_union arguments, or unexamined tags reached through
 * examined outer structs.
 */
extern void *side_effect(void);

struct BadSub;
struct InnerSub {
	struct BadSub (*p)[2];
};
struct OuterSub {
	struct InnerSub sub;
};
enum { EXAM_OUTER_SUB = sizeof(struct OuterSub) };
struct BadSub {
	int b : 65;
};

struct BadIdx;
struct InnerIdx {
	struct BadIdx (*p)[2];
};
enum { EXAM_INNER_IDX = sizeof(struct InnerIdx) };
struct BadIdx {
	int b : 65;
};

struct BadTu;
union __attribute__((transparent_union)) U_tu {
	struct BadTu (*p)[2];
	int *ip;
};
enum { EXAM_U_TU = sizeof(union U_tu) };
struct BadTu {
	int b : 65;
};
extern int take_tu(union U_tu u);

struct BadDeep {
	int b : 65;
};
struct InnerDeep {
	struct BadDeep (*bp)[2];
};
enum { EXAM_INNER_DEEP = sizeof(struct InnerDeep) };
struct MidDeep {
	typeof(((struct InnerDeep *)0)->bp[0]) x;
};
struct OuterDeep {
	struct MidDeep *mp;
};
enum { EXAM_OUTER_DEEP = sizeof(struct OuterDeep) };

unsigned long probes(void)
{
	unsigned long r = 0;

	r += __builtin_object_size(
		_Generic((struct OuterSub){ .sub = (int *)0 },
			 struct OuterSub: (void *)0,
			 default: side_effect()),
		0);
	r += __builtin_object_size(
		((struct InnerIdx[1]){ [0] = (int *)0 }) ?
			(void *)0 : side_effect(),
		0);
	r += __builtin_object_size(
		(sizeof(take_tu((int *)0)) > 0) ? (void *)0 : side_effect(),
		0);
	r += __builtin_object_size(
		(sizeof(*((struct OuterDeep *)0)->mp) > 0) ?
			(void *)0 : side_effect(),
		0);
	return r;
}

int trigger_after(void)
{
	return (int)(sizeof(struct BadSub) + sizeof(struct BadIdx) +
		     sizeof(struct BadTu) + sizeof(struct BadDeep));
}

/*
 * check-name: probe-filter-members-elided-tu
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
probe-filter-members-elided-tu.c:61:46: warning: missing braces around initializer
probe-filter-members-elided-tu.c:18:15: error: bitfield 'b' is wider (65) than its type (int)
probe-filter-members-elided-tu.c:27:15: error: bitfield 'b' is wider (65) than its type (int)
probe-filter-members-elided-tu.c:37:15: error: bitfield 'b' is wider (65) than its type (int)
probe-filter-members-elided-tu.c:42:15: error: bitfield 'b' is wider (65) than its type (int)
 * check-error-end
 */
