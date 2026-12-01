#define u "hello "
#define U "world "
static const char s1[] = u"a";
static const char s2[] = U"b";
_Static_assert(sizeof(s1) == sizeof("hello a"), "u is a macro in C99");
_Static_assert(sizeof(s2) == sizeof("world b"), "U is a macro in C99");

/*
 * check-name: u and U are not string literal prefixes in strict C99
 * check-command: sparse -std=c99 -Wno-decl $file
 */
