extern void sink(int);

void vrp_switch_to_br(int x, int y)
{
	if (x > 10) {
		sink(99);
		switch (x) {
		case 1:
			sink(1);
			break;
		case 2:
			sink(2);
			break;
		default:
			goto done;
		}
	}
	if (y)
		sink(42);
done:
	sink(0);
}

/*
 * check-name: vrp-switch-to-br-size
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: br          \.L
 * check-output-excludes: br\.32
 */
