#include <stdio.h>
#include <stdlib.h>
#include <syscall.h>

int
main (int argc, char *argv[])
{
  int a, b, c, d;

  if (argc != 5)
    {
      printf ("usage: additional [num1] [num2] [num3] [num4]\n");
      return 1;
    }

  a = atoi (argv[1]);
  b = atoi (argv[2]);
  c = atoi (argv[3]);
  d = atoi (argv[4]);

  printf ("%d %d\n",
          fibonacci (a),
          max_of_four_int (a, b, c, d));

  return 0;
}
