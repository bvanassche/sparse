/*
 * Function parameter and return types may be incomplete struct types in a
 * declaration. sparse-llvm must not use an opaque LLVM struct type for
 * them since LLVM requires first-class types. An incomplete struct that is
 * only used through pointers or by an external declaration may stay opaque.
 */
struct Undef;
extern int take_undef(struct Undef x);
int (*get_fn(void))(struct Undef) { return take_undef; }

struct Ret;
extern struct Ret ret_undef(void);
struct Ret (*get_ret(void))(void) { return ret_undef; }

struct FnPtr;
void (*fp)(struct FnPtr);
extern void take_fnptr(struct FnPtr x);
void set_fp(void) { fp = take_fnptr; }

struct Late;
extern int take_late(struct Late x);
int (*get_late(void))(struct Late) { return take_late; }
struct Late { short s; };

struct G;
extern struct G gu;
struct G *addr_gu(void) { return &gu; }

/*
 * check-name: llvm-incomplete-struct-param
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: %struct\\.Undef = type {}
 * check-output-contains: %struct\\.Ret = type {}
 * check-output-contains: %struct\\.FnPtr = type {}
 * check-output-contains: %struct\\.Late = type { i16 }
 * check-output-contains: %struct\\.G = type opaque
 * check-output-contains: declare i32 @take_undef(%struct\\.Undef)
 * check-output-contains: declare %struct\\.Ret @ret_undef()
 * check-output-contains: declare void @take_fnptr(%struct\\.FnPtr)
 * check-output-contains: declare i32 @take_late(%struct\\.Late)
 * check-output-contains: @gu = external global %struct\\.G
 */
