#define __user __attribute__((address_space(1)))

void lock(void) __attribute__((context(0, 1)));
void unlock(void) __attribute__((context(1, 0)));

static inline _Bool pre_bool(_Bool __attribute__((force)) b)
{
	return b;
}
static inline _Bool pre_bool(_Bool __attribute__((force)) b);

static inline long pre_ptr_err(const void __attribute__((force)) *ptr)
{
	return (long)ptr;
}
static inline long pre_ptr_err(const void __attribute__((force)) *ptr);
