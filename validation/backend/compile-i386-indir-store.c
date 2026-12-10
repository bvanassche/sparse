/*
 * Verify compile-i386 stores through the target pointer for indirect
 * assignments (*p = v, s->b = v, p[i] = v) and indirect inc/dec ((*p)++,
 * ++(*p)) instead of mutating a stack temporary.
 */

struct pair {
	int a;
	long long b;
};

void store_char(char *p, char v) { *p = v; }
void store_short(short *p, short v) { *p = v; }
void store_int(int *p, int v) { *p = v; }
void store_ll(long long *p, long long v) { *p = v; }
void store_member(struct pair *p, long long v) { p->b = v; }

int postinc_int(int *p) { return (*p)++; }
int preinc_int(int *p) { return ++(*p); }
long long postinc_ll(long long *p) { return (*p)++; }
long long predec_ll(long long *p) { return --(*p); }

extern int *get_ptr(void);
int inc_once(void) { return (*get_ptr())++; }

/*
 * check-name: compile-i386-indir-store
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: movb[[:space:]]*%cl, (%eax)
 * check-output-contains: movw[[:space:]]*%cx, (%eax)
 * check-output-contains: movl[[:space:]]*%ecx, (%eax)
 * check-output-contains: movl[[:space:]]*%ecx, 4(%eax)
 * check-output-pattern(1): call[[:space:]]*get_ptr
 */
