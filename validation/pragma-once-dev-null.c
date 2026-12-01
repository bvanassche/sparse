#include "/dev/null"
#include "/dev/null"

static int x = 1;

/*
 * check-name: #pragma once /dev/null non-regular file include
 * check-command: sparse $file $file
 */
