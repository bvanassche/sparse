/*
 * Verify that base_type() does not combine an enclosing SYM_NODE object
 * address space (such as __rcu on a struct pointer) with a member's
 * SYM_PTR pointee address space (such as __user on a function pointer).
 */
#define __user __attribute__((address_space(__user)))
#define __rcu __attribute__((noderef, address_space(__rcu)))

typedef void __user (*handler_t)(int);

struct sig {
	handler_t sa_handler;
};

struct sighand {
	struct sig action[1];
};

struct task {
	struct sighand __rcu *sighand;
};

handler_t get_handler(struct task *t)
{
	return t->sighand->action[0].sa_handler;
}

void check_casts(int __user *u, int *k, handler_t __user *p)
{
	int *a = (int *)u;
	int __user *b = (int __user *)k;
	handler_t *q = (handler_t *)p;

	(void)a;
	(void)b;
	(void)q;
}

/*
 * check-name: address-space-ptr-member
 * check-command: sparse -Wno-decl -Waddress-space -Wcast-from-as -Wcast-to-as $file
 *
 * check-error-start
address-space-ptr-member.c:30:19: warning: cast removes address space '__user' of expression
address-space-ptr-member.c:31:26: warning: cast adds address space '__user' to expression
address-space-ptr-member.c:32:25: warning: cast removes address space '__user' of expression
address-space-ptr-member.c:25:34: warning: dereference of noderef expression
 * check-error-end
 */
