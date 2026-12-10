/*
 * Error recovery can leave a global symbol without an identifier.
 * find_tu_global_def() must not dereference the NULL ident of such a symbol.
 */
int if;
int after_bad = 1;

/*
 * check-name: compile-i386-noident
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^after_bad:
 * check-output-contains: \\.long[[:space:]]*1$
 *
 * check-error-start
backend/compile-i386-noident.c:5:5: error: Trying to use reserved word 'if' as identifier
 * check-error-end
 */
