/*
 * Inlining a K&R function with a narrow enumeration parameter must not emit
 * duplicate/unsilenceable -Wnocast warnings or false -Wcast-truncate warnings
 * on the promoted int -> declared enum entry conversion.
 */
#define __force __attribute__((force))
enum __attribute__((packed)) pe { PE0 = 0, PE1 = 1 };
enum __attribute__((packed)) spe { SPE0 = -1, SPE1 = 1 };
enum eb : _Bool { EB0, EB1 };
enum __attribute__((mode(HI))) me { ME0 };

typedef enum pe __attribute__((nocast)) ncpe;
typedef enum eb __attribute__((nocast)) nceb;

int kr_ncpe(x)
	ncpe x;
{
	return 0;
}

static inline int inl_ncpe(x)
	ncpe x;
{
	return 0;
}

static inline int inl_vncpe(x)
	volatile ncpe x;
{
	return (__force int)x;
}

static inline int inl_nceb(x)
	nceb x;
{
	return 0;
}

static inline int inl_pe(x)
	enum pe x;
{
	return x;
}

static inline int inl_pe_proto(int x);
static inline int inl_pe_proto(x)
	enum pe x;
{
	return x;
}

static inline int inl_spe(x)
	enum spe x;
{
	return x;
}

static inline int inl_me(x)
	enum me x;
{
	return x;
}

static inline int inl_eb(x)
	enum eb x;
{
	return x;
}

int test_calls(int i, short s, enum pe p)
{
	kr_ncpe(s);
	kr_ncpe((__force int)s);
	kr_ncpe(i);
	kr_ncpe(p);

	inl_ncpe(s);
	inl_ncpe((__force int)s);
	inl_ncpe(i);
	inl_ncpe(p);

	inl_vncpe((__force int)s);
	inl_vncpe(i);

	inl_nceb(s);
	inl_nceb((__force int)s);
	inl_nceb(i);
	inl_nceb(2);

	return inl_pe(1000) + inl_pe_proto(1000) + inl_spe(1000) +
	       inl_me(100000) + inl_eb(2) + inl_eb(i);
}

/*
 * check-name: inline-kr-enum-promote
 * check-command: sparse -std=gnu17 -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
inline-kr-enum-promote.c:72:17: warning: implicit cast to nocast type
inline-kr-enum-promote.c:75:17: warning: implicit cast to nocast type
inline-kr-enum-promote.c:77:18: warning: implicit cast to nocast type
inline-kr-enum-promote.c:80:18: warning: implicit cast to nocast type
inline-kr-enum-promote.c:85:18: warning: implicit cast to nocast type
 * check-error-end
 */
