enum E : int;

static inline int deref_e(enum E *p)
{
	return *p;
}
