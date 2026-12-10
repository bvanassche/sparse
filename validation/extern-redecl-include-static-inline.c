/*
 * A static inline declaration in a -include preamble followed by an inline
 * definition without 'static' in the translation unit: the definition must
 * be linked to the declaration from the preamble.
 */
int call(void);
int call(void) { return f(1) + g2(2); }
inline int f(int x) { return x; }
inline int g(int x) { return x; }

/*
 * check-name: static inline preamble declaration and inline definition
 * check-command: test-linearize -Wno-decl -include ./extern-redecl-include-static-inline.inc $file
 *
 * check-output-ignore
 * check-output-excludes: call\\.
 * check-output-contains: ret\\.32 *\\$3
 */
