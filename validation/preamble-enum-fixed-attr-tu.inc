enum E : unsigned char;
extern enum E g;
extern typeof(char[_Alignof(enum E)]) ga;

static inline int hdr_align(void)
{
	return _Alignof(enum E);
}
