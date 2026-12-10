extern int fa(int x);
inline int fa(int x) { return x + 1; }

int fc(int x);
inline int fc(int x) { return x + 1; }

inline int fd(int x) { return x + 1; }
extern int fd(int x);

int fe(int x) { return x + 1; }

int ff(int x) { return x + 1; }

extern int fg(int x);
inline int fg(int x) { return x + 1; }

/* Valid controls: */
extern int fh(int x);
inline int fh(int x) { return x + 1; }

extern inline int fi(int x) { return x + 1; }
extern int fi(int x);

/* C99/C11 6.7.4p7: 'extern inline' decl also triggers external def on bare inline. */
inline int fj(int x) { return x + 1; }
extern inline int fj(int x);

extern inline int fk(int x);
inline int fk(int x) { return x + 1; }

int fl(int x) { return x + 1; }

int fm(int x) { return x + 1; }

extern inline int fn(int x);
inline int fn(int x) { return x + 1; }

/* Valid controls: pure extern inline decl & GNU89 extern inline def stay TU-local. */
extern inline int fo(int x);
extern inline int fp(int x) { return x + 1; }
extern inline int fp(int x);
