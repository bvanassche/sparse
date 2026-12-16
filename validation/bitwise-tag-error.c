#define __bitwise __attribute__((bitwise))

struct __bitwise s_pre { int x; };
struct s_post { int x; } __bitwise;
struct s_existing { int x; };
static struct __bitwise s_existing v_sex;
typedef struct { int x; } __bitwise s_td_anon;
typedef union { int x; } __bitwise u_td_anon;
union __bitwise u_pre { int x; };
union u_post { int x; } __bitwise;
struct [[gnu::bitwise]] s_c23_pre { int x; };
struct s_c23_post { int x; } [[gnu::bitwise]];
static union [[gnu::bitwise]] u_existing { int x; } u_v;

static void f(void)
{
	(void)v_sex;
	(void)u_v;
}

/*
 * check-name: bitwise-tag-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-tag-error.c:3:34: error: invalid modifier
bitwise-tag-error.c:4:35: error: invalid modifier
bitwise-tag-error.c:6:36: error: invalid modifier
bitwise-tag-error.c:7:37: error: invalid modifier
bitwise-tag-error.c:8:36: error: invalid modifier
bitwise-tag-error.c:9:33: error: invalid modifier
bitwise-tag-error.c:10:34: error: invalid modifier
bitwise-tag-error.c:11:45: error: invalid modifier
bitwise-tag-error.c:12:46: error: invalid modifier
bitwise-tag-error.c:13:53: error: invalid modifier
 * check-error-end
 */
