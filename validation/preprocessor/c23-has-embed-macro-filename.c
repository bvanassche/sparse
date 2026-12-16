#define F "base-file.h"
#define LP (

#if __has_embed(F prefix(LP)) != __STDC_EMBED_FOUND__
#error has_embed failed
#endif

int ok = 1;

/*
 * check-name: c23-has-embed-macro-filename
 * check-command: sparse -std=c23 -Wno-decl $file
 */
