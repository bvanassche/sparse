_Alignas(1LL << 32) int a;
_Alignas(1ULL << 40) int b;

/*
 * check-name: c11-alignas-overflow
 * check-command: sparse -std=c11 -Wno-decl $file
 *
 * check-error-start
c11-alignas-overflow.c:1:21: warning: requested alignment is too large
c11-alignas-overflow.c:2:22: warning: requested alignment is too large
 * check-error-end
 */
