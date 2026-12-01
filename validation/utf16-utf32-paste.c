/* Token-pasting u/U/L + narrow reuse must not corrupt the narrow string */
#define CHECK_U16(s) \
	_Static_assert(sizeof(u ## s) == 4, "u16"); \
	_Static_assert(sizeof(s) == 3, "u16 corrupted narrow");
#define CHECK_U32(s) \
	_Static_assert(sizeof(U ## s) == 8, "u32"); \
	_Static_assert(sizeof(s) == 3, "u32 corrupted narrow");
#define CHECK_WCHAR(s) \
	_Static_assert(sizeof(L ## s) == 2 * sizeof(__WCHAR_TYPE__), "wchar"); \
	_Static_assert(sizeof(s) == 3, "wchar corrupted narrow");
#define CHECK_UCN(s) \
	_Static_assert(sizeof(u ## s) == 4, "u16 ucn"); \
	_Static_assert(sizeof(s) == 3, "ucn corrupted narrow");

CHECK_U16("é")
CHECK_U32("é")
CHECK_WCHAR("é")
CHECK_UCN("\u00e9")

/* Narrow-first concatenation with UTF-16 / UTF-32 */
_Static_assert(sizeof("a" u"é") == 6, "narrow + u16");
_Static_assert(sizeof("é" u"a") == 6, "narrow utf8 + u16");
_Static_assert(sizeof("a" U"é") == 12, "narrow + u32");

/* Exact-fit UTF-16 surrogate pair without NUL and too-long initializers */
static const unsigned short exact_surr[2] = u"😀";
static const unsigned short too_short_ascii[4] = u"abcde";
static const unsigned short too_short_surr[1] = u"😀";

/*
 * check-name: utf16-utf32-paste
 * check-command: sparse -std=c11 -Wno-decl -Winit-cstring $file
 *
 * check-error-start
utf16-utf32-paste.c:26:45: warning: too long initializer-string for array of char(no space for nul char)
utf16-utf32-paste.c:27:50: warning: too long initializer-string for array of char
utf16-utf32-paste.c:28:49: warning: too long initializer-string for array of char
 * check-error-end
 */
