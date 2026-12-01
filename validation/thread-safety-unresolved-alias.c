struct __attribute__((capability("spinlock"))) spinlock { int x; };
struct wq {
	struct spinlock lock;
	int data __attribute__((guarded_by(lock)));
};
struct req {
	struct wq *head;
};

void spin_lock(struct spinlock *l) __attribute__((acquire_capability(l)));
void spin_unlock(struct spinlock *l) __attribute__((release_capability(l)));
int cond(void);

#define load_acquire(p) ({ \
	__typeof__(*(p)) __v; \
	__asm__ __volatile__("" : "=r"(__v) : "m"(*(p))); \
	__v; \
})

void test_unresolved_load_ok(struct req *r)
{
	struct wq *head = load_acquire(&r->head);
	spin_lock(&head->lock);
	head->data = 1;
	spin_unlock(&head->lock);
}

void test_unresolved_load_leak(struct req *r)
{
	struct wq *head = load_acquire(&r->head);
	spin_lock(&head->lock);
}

void test_distinct_unresolved_loads(struct req *r)
{
	struct wq *a = load_acquire(&r->head);
	struct wq *b = load_acquire(&r->head);
	spin_lock(&a->lock);
	b->data = 1;
	spin_unlock(&a->lock);
}

void test_stmt_expr_local_alias(struct wq *w)
{
	struct wq *a = ({
		struct wq *tmp = w;
		tmp;
	});
	spin_lock(&a->lock);
	w->data = 1;
	spin_unlock(&w->lock);
}

void test_reassigned_local_alias(struct wq *w1, struct wq *w2)
{
	struct wq *p = w1;
	spin_lock(&p->lock);
	p = w2;
	spin_unlock(&p->lock);
	spin_unlock(&w1->lock);
}

/*
 * check-name: thread-safety unresolved local pointer aliases
 * check-command: sparse -Wno-decl -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-unresolved-alias.c:32:1: warning: spinlock 'head->lock' is still held at the end of function
thread-safety-unresolved-alias.c:31:18: note: spinlock acquired here
thread-safety-unresolved-alias.c:39:10: warning: writing variable 'data' requires holding spinlock 'b->lock' exclusively
thread-safety-unresolved-alias.c:39:10: note: found near match 'a->lock'
thread-safety-unresolved-alias.c:59:20: warning: releasing spinlock 'w2->lock' that was not held
 * check-error-end
 */
