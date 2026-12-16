#define B A
#define A "base-file.h" limit(1) B
#if __has_embed(A) != __STDC_EMBED_NOT_FOUND__
int has_embed_ok = 1;
#endif

#define BP P
#define P prefix(BP,
const unsigned char arr[] = {
#embed "base-file.h" limit(1) P 1)
};

/*
 * check-name: c23-embed-untaint-bluepaint
 * check-command: sparse -std=c23 -E -Ipreprocessor $file
 *
 * check-output-ignore
 * check-output-contains: const unsigned char arr\\[\\] = {P, 1
 * check-output-excludes: prefix(BP
 */
