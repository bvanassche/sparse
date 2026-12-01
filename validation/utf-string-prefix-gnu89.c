#define u "hello "
#define U "world "
static const char s1[] = u"a";
static const char s2[] = U"b";
_Static_assert(sizeof(s1) == sizeof("hello a"), "u is a macro in gnu89");
_Static_assert(sizeof(s2) == sizeof("world b"), "U is a macro in gnu89");

/*
 * check-name: u and U are not string literal prefixes in explicit gnu89
 * check-command: sparse -std=gnu89 -Wno-decl $file
 */
