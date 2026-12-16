#define NS gnu
#define A gnu::
#define COLON2 ::
#define BAR bar
#define EMPTY
#define LIM limit
#define ARG (0)
#define WRAP_NS(x) NS::BAR(x)

#if __has_embed("options.h" NS::limit(-1)) == __STDC_EMBED_NOT_FOUND__
int ns_limit_neg = 1;
#endif
#if __has_embed("options.h" NS::limit(0) limit(5)) == __STDC_EMBED_NOT_FOUND__
int ns_limit_dup = 1;
#endif
#if __has_embed("options.h" NS::bar(1)) == __STDC_EMBED_NOT_FOUND__
int ns_bar = 1;
#endif
#if __has_embed("options.h" A bar(1)) == __STDC_EMBED_NOT_FOUND__
int a_bar = 1;
#endif
#if __has_embed("options.h" gnu COLON2 bar(1)) == __STDC_EMBED_NOT_FOUND__
int colon2_bar = 1;
#endif
#if __has_embed("options.h" gnu::BAR(1)) == __STDC_EMBED_NOT_FOUND__
int bar_macro = 1;
#endif
#if __has_embed("options.h" EMPTY gnu::EMPTY bar(1)) == __STDC_EMBED_NOT_FOUND__
int empty_attr = 1;
#endif
#if __has_embed("options.h" LIM ARG EMPTY) == __STDC_EMBED_EMPTY__
int lim_arg = 1;
#endif

#if __has_embed("options.h" NS::1)
int bad1 = 1;
#endif
#if __has_embed("options.h" gnu::EMPTY)
int bad2 = 1;
#endif
#if __has_embed("options.h" A)
int bad3 = 1;
#endif

static const unsigned char e1[] = {
#embed "options.h" NS::bar(1)
0 };
static const unsigned char e2[] = {
#embed "options.h" A BAR(1)
0 };
static const unsigned char e3[] = {
#embed "options.h" gnu COLON2 BAR(1)
0 };
static const unsigned char e4[] = {
#embed "options.h" WRAP_NS(1)
0 };
static const unsigned char e5[] = {
#embed "options.h" NS::1
0 };
static const unsigned char e6[] = {
#embed "options.h" gnu::EMPTY
0 };

int after_untaint = WRAP_NS(1);

/*
 * check-name: c23-embed-macro-params
 * check-command: sparse -std=c23 -E -I.. $file
 *
 * check-output-start

int ns_limit_neg = 1;
int ns_limit_dup = 1;
int ns_bar = 1;
int a_bar = 1;
int colon2_bar = 1;
int bar_macro = 1;
int empty_attr = 1;
int lim_arg = 1;
static const unsigned char e1[] = {
0 };
static const unsigned char e2[] = {
0 };
static const unsigned char e3[] = {
0 };
static const unsigned char e4[] = {
0 };
static const unsigned char e5[] = {
0 };
static const unsigned char e6[] = {
0 };
int after_untaint = gnu::bar(1);
 * check-output-end
 *
 * check-error-start
preprocessor/c23-embed-macro-params.c:35:33: error: identifier expected
preprocessor/c23-embed-macro-params.c:38:33: error: identifier expected
preprocessor/c23-embed-macro-params.c:41:29: error: identifier expected
preprocessor/c23-embed-macro-params.c:46:20: error: unknown embed parameter 'gnu::bar'
preprocessor/c23-embed-macro-params.c:49:20: error: unknown embed parameter 'gnu::bar'
preprocessor/c23-embed-macro-params.c:52:20: error: unknown embed parameter 'gnu::bar'
preprocessor/c23-embed-macro-params.c:55:20: error: unknown embed parameter 'gnu::bar'
preprocessor/c23-embed-macro-params.c:58:24: error: identifier expected
preprocessor/c23-embed-macro-params.c:61:24: error: identifier expected
 * check-error-end
 */
