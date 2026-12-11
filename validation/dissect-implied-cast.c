static int g = 1.5;

int f(long x)
{
	return x;
}

/*
 * check-name: dissect-implied-cast
 * check-command: test-dissect --param=dissect-show-all-symbols -include ./dissect-implied-cast.inc $file
 *
 * check-output-start

FILE: dissect-implied-cast.c

   1:12                   def   v g                                int
   1:12                   -w-   v g                                int

FILE: ./dissect-implied-cast.inc

   1:12                   def   f h                                int ( ... )
   1:14  h                def . v c                                int
   1:21  h                def . v a                                int
   1:28  h                def . v b                                long
   3:16  h                --r . v c                                int
   3:20  h                --r . v a                                int
   3:24  h                --r . v b                                long

FILE: dissect-implied-cast.c

   3:5                    def   f f                                int ( ... )
   3:7   f                def . v x                                long
   5:16  f                -r- . v x                                long
 * check-output-end
 */
