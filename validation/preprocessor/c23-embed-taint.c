#define BAD_PARAM unknown_param(1)
static const unsigned char e1[] = {
#embed "c23-has-include-outside-unclosed-a.inc" BAD_PARAM
0 };
int after_embed_unknown = BAD_PARAM;

#define BAD_LIM limit(1
static const unsigned char e2[] = {
#embed "c23-has-include-outside-unclosed-a.inc" BAD_LIM
0 };
int after_embed_lim = BAD_LIM );

#define BAD_FILE 123
static const unsigned char e3[] = {
#embed BAD_FILE
0 };
int after_embed_file = BAD_FILE;

#define BAD_EXPR limit(1 +)
static const unsigned char e4[] = {
#embed "c23-has-include-outside-unclosed-a.inc" BAD_EXPR suffix(,)
0 };
#define S_(x) #x
#define S(x) S_(x)
const char *after_embed_expr = S(BAD_EXPR);

#define BAD_HE limit(1) limit(2)
#if __has_embed("c23-has-include-outside-unclosed-a.inc" BAD_HE)
int he_bad = 1;
#endif
const char *after_has_embed = S(BAD_HE);

#define EMPTY_NAME ""
#define CALL_HI(x) __has_include(x)
#define CALL_HE(x) __has_embed(x)
#if CALL_HI(EMPTY_NAME)
int hi_empty = 1;
#endif
#if CALL_HE(EMPTY_NAME)
int he_empty = 1;
#endif
const char *after_empty_name = EMPTY_NAME;

#define VAL 42
#define WRAP_PREF(x) prefix(x)
#if __has_embed("c23-has-include-outside-unclosed-a.inc" WRAP_PREF(VAL))
int val_seen = VAL;
#endif

#undef BAD_PARAM
#define BAD_PARAM 99
int after_redef = BAD_PARAM;

/*
 * check-name: c23-embed-taint
 * check-command: sparse -std=c23 -E -Ipreprocessor $file
 *
 * check-output-start

static const unsigned char e1[] = {
0 };
int after_embed_unknown = unknown_param(1);
static const unsigned char e2[] = {
0 };
int after_embed_lim = limit(1 );
static const unsigned char e3[] = {
0 };
int after_embed_file = 123;
static const unsigned char e4[] = {
0 };
const char *after_embed_expr = "limit(1 +)";
const char *after_has_embed = "limit(1) limit(2)";
const char *after_empty_name = "";
int val_seen = 42;
int after_redef = 99;
 * check-output-end
 *
 * check-error-start
preprocessor/c23-embed-taint.c:3:49: error: unknown embed parameter 'unknown_param'
preprocessor/c23-embed-taint.c:9:49: error: expected ')'
preprocessor/c23-embed-taint.c:15:8: error: expected "FILENAME" or <FILENAME>
preprocessor/c23-embed-taint.c:21:49: error: No right hand side of '+'-expression
preprocessor/c23-embed-taint.c:28:58: error: duplicate embed parameter 'limit'
preprocessor/c23-embed-taint.c:36:5: error: empty filename
preprocessor/c23-embed-taint.c:39:5: error: empty filename
 * check-error-end
 */
