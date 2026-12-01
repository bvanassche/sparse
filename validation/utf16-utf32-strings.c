typedef unsigned short char16_t;
typedef unsigned int char32_t;

_Static_assert(sizeof(u"a") == 2 * sizeof(char16_t), "u16 size");
_Static_assert(sizeof(U"a") == 2 * sizeof(char32_t), "u32 size");
_Static_assert(sizeof(L"a") == 2 * sizeof(__WCHAR_TYPE__), "wchar size");
_Static_assert(_Generic(u"a"[0], unsigned short: 1, default: 0), "u16 elem");
_Static_assert(_Generic(U"a"[0], unsigned int: 1, default: 0), "u32 elem");

static const char16_t s16[] = u"abc";
static const char32_t s32[] = U"abc";
static const char16_t b16[] = { u"abc" };
static const char16_t f16[8] = u"abc";
_Static_assert(sizeof(s16) == 4 * sizeof(char16_t), "s16");
_Static_assert(sizeof(s32) == 4 * sizeof(char32_t), "s32");
_Static_assert(sizeof(b16) == 4 * sizeof(char16_t), "b16");
static const char16_t *p16 = u"abc";
static const char32_t *p32 = U"abc";
static const __WCHAR_TYPE__ w[] = L"abc";

_Static_assert(sizeof(u"\U0001F600") == 3 * sizeof(char16_t), "u16 surrogate pair");
_Static_assert(sizeof(u"é") == 2 * sizeof(char16_t), "u16 utf8");
_Static_assert(sizeof(U"é") == 2 * sizeof(char32_t), "u32 utf8");

static const void *bad1 = L"a" u"b";
static const void *bad2 = u"a" U"b";
static const unsigned short bad3[] = U"abc";
static const unsigned short bad4[] = "abc";
static const char bad5[] = u"ab";
static const int bad6[] = U"ab";

_Static_assert(_Alignof(u"a") == _Alignof(char16_t), "u16 align");
_Static_assert(_Alignof(U"a") == _Alignof(char32_t), "u32 align");
_Static_assert(_Alignof(L"a") == _Alignof(__WCHAR_TYPE__), "wchar align");

/*
 * check-name: UTF-16 and UTF-32 string literals
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
utf16-utf32-strings.c:25:27: error: unsupported non-standard concatenation of string literals
utf16-utf32-strings.c:26:27: error: unsupported non-standard concatenation of string literals
utf16-utf32-strings.c:27:38: error: invalid initializer
utf16-utf32-strings.c:28:38: error: invalid initializer
utf16-utf32-strings.c:29:28: error: invalid initializer
utf16-utf32-strings.c:30:27: error: invalid initializer
 * check-error-end
 */
