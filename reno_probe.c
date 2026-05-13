#include <stdio.h>
#include <stdlib.h>

#include "vice_fastlink.h"

int
main(int argc, char **argv)
{
	const char *path;
	word entry;

	path = argc > 1 ? argv[1] : "reno.out";
	if (!vice_load_a65(path, &entry))
		return 1;
	printf("entry=$%04x\n", entry);
	return 0;
}
