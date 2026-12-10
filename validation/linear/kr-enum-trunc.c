/*
 * K&R parameters of narrow enumeration types receive a promoted 'int' argument
 * in the calling convention and must convert it to the declared enumeration
 * type on function entry (truncation for byte/halfword enums and zero
 * comparison for _Bool-backed enums), including when inlined.
 */
enum __attribute__((packed)) pe { PE0 = 0, PE1 = 1 };
enum __attribute__((packed)) spe { SPE0 = -1, SPE1 = 1 };
enum fe : unsigned char { FE0 };
enum eb : _Bool { EB0, EB1 };
enum __attribute__((mode(HI))) me { ME0 };

int f_pe(x)
	enum pe x;
{
	return x;
}

int f_spe(x)
	enum spe x;
{
	return x;
}

int f_fe(x)
	enum fe x;
{
	return x;
}

int f_eb(x)
	enum eb x;
{
	return x;
}

int f_me(x)
	enum me x;
{
	return x;
}

static inline int inl_pe(x)
	enum pe x;
{
	return x;
}

static inline int inl_eb(x)
	enum eb x;
{
	return x;
}

int call_inl(int v)
{
	return inl_pe(v) + inl_eb(v);
}

enum eb f_kr(x, c)
	enum eb x;
	int c;
{
	enum eb r = EB0;
	if (c)
		r = x;
	return r;
}

void f_store(x, p)
	enum eb x;
	enum eb *p;
{
	*p = x;
}

int f_switch(x)
	enum eb x;
{
	switch (x) {
	case EB0:
		return 10;
	case EB1:
		return 20;
	}
	return 0;
}

/*
 * check-name: kr-enum-trunc
 * check-command: test-linearize -std=gnu17 -Wno-decl -Wno-old-style-definition $file
 *
 * check-output-ignore
 * check-output-pattern(3): and\\.32 .* <- %arg1, \\$255
 * check-output-contains: trunc\\.8 .* <- (32) %arg1
 * check-output-contains: sext\\.32 .* <- (8)
 * check-output-pattern(2): setne\\.32 .* <- %arg1, \\$0
 * check-output-pattern(3): setne\\.8 .* <- %arg1, \\$0
 * check-output-contains: select\\.8
 * check-output-contains: store\\.8
 * check-output-contains: switch\\.8
 * check-output-contains: and\\.32 .* <- %arg1, \\$0xffff
 * check-output-excludes: ret\\.32[[:space:]]*%arg1
 * check-output-excludes: setne\\.1
 */
