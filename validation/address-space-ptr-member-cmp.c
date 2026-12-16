#define __rcu __attribute__((address_space(1)))
#define __user __attribute__((address_space(2)))

typedef void (__user *sighandler_t)(int);

struct k_sigaction {
	sighandler_t sa_handler;
};

sighandler_t test_cond_member(struct k_sigaction __rcu *p, sighandler_t h, int c)
{
	return c ? p->sa_handler : h;
}

/*
 * check-name: pointer member with pointee address space in conditional
 * check-command: sparse -Wno-decl $file
 */
