static int s_arr[2] = { (int)(long)&s_arr, 1 };

int *use_arr(void)
{
	return s_arr;
}

static int _Alignas(32) s_arr[2];

static int s_x = (int)(long)&s_x;

int *use_x(void)
{
	return &s_x;
}

static int _Alignas(32) s_x;

/*
 * check-name: llvm-failed-static-init-alignas
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @s_arr = private global .2 x i32. zeroinitializer, align 32
 * check-output-contains: @s_x = private global i32 0, align 32
 * check-error-ignore
 */
