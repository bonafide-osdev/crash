//              ---- main.c ----
// this source code (making up part of crash)
// is copyright 2008 ScottNZ LTD, ALL RIGHTS RESERVED
// this code is covered by the BGL (BFOS Global License)

// A console for a program that hasn't got one of its own: terminal PROGRAM [ARGUMENTS]. (crash's "new" starts
// this)

#include "stdio.h"
#include "string.h"
#include "sys/os.h"
#include "extra/diag.h"
#include "auth/auth.h"
#include "con/con.h"
#include "loader/start.h"
#include "thing/thing.h"

int main(int argc, char **argv)
{
	set_description("terminal");
	if (argc < 2 || !auth_init_connect())
	{
		return 1;
	}
	const char *slash = strrchr(argv[1], '/'); // (its name, without where it is)
	con *console = con_create(slash ? slash + 1 : argv[1], (size_2d){ 80, 24 });
	thing *screen = (console == NULL) ? NULL : con_to_thing(console);
	if (screen == NULL)
	{
		printf("TERMINAL: couldn't create a console\n");
		return 1;
	}
	__libc_set_default_output(screen);
	program p;
	if (!program_run(argv[1], argc - 1, &argv[1], 0, &p))
	{
		printf("Couldn't start %s\n", argv[1]);
	}
	else
	{
		const int status = program_wait(&p);
		if (status == PROGRAM_CRASHED)
		{
			printf("\nIt stopped without saying why");
		}
		else if (status != 0 && status != PROGRAM_STOPPED)
		{
			printf("\nIt returned %d", status);
		}
	}
	printf("\n(Press Enter to close this)\n");
	int c;
	do
	{
		c = getchar();
	} while (c != '\n' && c != '\r' && c != EOF);
	return 0;
}
