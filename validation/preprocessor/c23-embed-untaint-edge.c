#define A foo() B
#define B bar() A
#if __has_embed("/dev/null" A)
int bad_rec = 1;
#endif

#define LPAREN (
#define RPAREN )
#if __has_embed("base-file.h" prefix LPAREN 1) suffix LPAREN 2))
int has_embed_lp = 1;
#endif

const unsigned char empty_lp[] = {
#embed "/dev/null" prefix LPAREN 1,) suffix LPAREN , 2) if_empty(0)
};

const unsigned char pfx_sfx_lp[] = {
#embed "base-file.h" limit(1) prefix(LPAREN 42 RPAREN ,) suffix LPAREN , 0)
};

const unsigned char both_lp[] = {
#embed "base-file.h" limit(1) prefix LPAREN 1,) suffix LPAREN , 2)
};

#define BM M
#define M prefix(BM,)
const unsigned char self_ref[] = {
#embed "base-file.h" limit(1) M
};

/*
 * check-name: c23-embed-untaint-edge
 * check-command: sparse -std=c23 -E -Ipreprocessor $file
 *
 * check-output-ignore
 * check-output-contains: int has_embed_lp = 1;
 * check-output-contains: const unsigned char empty_lp\\[\\] = {0
 * check-output-contains: const unsigned char pfx_sfx_lp\\[\\] = {( 42 ) , [0-9][0-9]* , 0
 * check-output-contains: const unsigned char both_lp\\[\\] = { 1, [0-9][0-9]* , 2
 * check-output-contains: const unsigned char self_ref\\[\\] = {M, [0-9][0-9]*
 * check-output-excludes: LPAREN 42
 * check-output-excludes: bad_rec
 */
