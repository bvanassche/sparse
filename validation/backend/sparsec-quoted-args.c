#ifndef FOO
#error missing FOO
#endif

_Static_assert(sizeof(FOO) == 12, "FOO must keep space");

int x = undefined_trigger;

/*
 * check-name: sparsec-quoted-args
 * check-command: sparsec -Wno-decl '-DFOO="hello world"' $file
 * check-exit-value: 1
 *
 * check-error-start
backend/sparsec-quoted-args.c:7:9: error: undefined identifier 'undefined_trigger'
 * check-error-end
 */
