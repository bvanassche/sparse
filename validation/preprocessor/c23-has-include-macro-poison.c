#define stddef wrong_poison_ident
#define wrong_poison_ident 1

#if __has_include(<stddef.h> extra)
int bad = 1;
#endif

#if __has_include("options.h" extra)
int bad2 = 1;
#endif

/*
 * check-name: c23-has-include-macro-poison
 * check-command: sparse -std=c23 -E -I.. $file
 *
 * check-output-ignore
 * check-error-start
preprocessor/c23-has-include-macro-poison.c:4:30: error: expected ')'
preprocessor/c23-has-include-macro-poison.c:8:31: error: expected ')'
 * check-error-end
 */
