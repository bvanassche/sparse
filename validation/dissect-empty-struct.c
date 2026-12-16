struct Empty {};
void f_empty(struct Empty *a, struct Empty *b) { *a = *b; }

union EmptyU {};
void f_empty_u(union EmptyU *a, union EmptyU *b) { *a = *b; }

struct Fwd;
int f_fwd(struct Fwd *p) { return p->x; }

struct Later;
void use_later(struct Later *p) { (void)p; }
struct Later { int z; };
int get_later(struct Later *p) { return p->z; }

/*
 * check-name: dissect-empty-struct
 * check-command: test-dissect -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: f_empty[[:space:]]*-w-[[:space:]]*m Empty\\.\\*[[:space:]]*struct Empty
 * check-output-contains: f_empty_u[[:space:]]*-w-[[:space:]]*m EmptyU\\.\\*[[:space:]]*union EmptyU
 * check-output-contains: f_fwd[[:space:]]*-r-[[:space:]]*m Fwd\\.x[[:space:]]*bad type
 * check-output-contains: def[[:space:]]*s Later
 * check-output-contains: def[[:space:]]*m Later\\.z
 * check-output-excludes: r_member bad sym
 */
