#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;
typedef unsigned int __bitwise le32;

extern int g20;

typedef typeof((void)g20, (be32)0) td_chain_ok;
typedef be32 td_chain_ok;

typedef typeof((void)g20, (be32)0) td_chain_bad;
typedef le32 td_chain_bad;

/*
 * check-name: bitwise-typedef-typeof-chain-conflict
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-typedef-typeof-chain-conflict.c:11:14: error: symbol 'td_chain_bad' redeclared with different type (different base types):
bitwise-typedef-typeof-chain-conflict.c:11:14:    restricted le32 [usertype] td_chain_bad
bitwise-typedef-typeof-chain-conflict.c:10:36: note: previously declared as:
bitwise-typedef-typeof-chain-conflict.c:10:36:    restricted be32 [usertype] td_chain_bad
 * check-error-end
 */
