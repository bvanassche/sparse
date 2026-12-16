#if 1 +
#endif
const unsigned char a[] = {
#embed "base-file.h" limit(1 / 0)
0 };

/*
 * check-name: c23-embed-limit-after-error
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
preprocessor/c23-embed-limit-after-error.c:16:0: error: No right hand side of '+'-expression
preprocessor/c23-embed-limit-after-error.c:4:30: error: bad constant expression
 * check-error-end
 */
