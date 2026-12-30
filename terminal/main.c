//              ---- main.c ----
// this source code (making up part of crash)
// is copyright 2026 Scott Parlane
// SPDX-License-Identifier: GPL-3.0-only

// A console for a program that hasn't got one of its own: terminal [--later] PROGRAM [ARGUMENTS]. (crash's "new" starts
// this. So does the terminal that's a window, which shows the console that this makes.) --later: it's only made once the
// program prints something

#include "stdio.h"
#include "string.h"
#include "sys/os.h"
#include "extra/diag.h"
#include "auth/auth.h"
#include "con/con.h"
#include "loader/start.h"
#include "thing/thing.h"
#include "vfs/file.h"

static const char *title;
static thing *screen = NULL;

static bool make_console(void)
{
	if (screen == NULL)
	{
		con *ours = con_create(title, (size_2d){ 80, 24 });
		screen = (ours == NULL) ? NULL : con_to_thing(ours);
	}
	return screen != NULL;
}

// What the program prints and reads goes to these, until there's a console
static bool write_string(void *unused, const void *data, size_t length)
{
	(void)unused;
	return make_console() && thing_write_s(screen, data, length);
}

static bool write_char(void *unused, char data)
{
	return write_string(unused, &data, 1);
}

static int read_char(void *unused)
{
	(void)unused;
	return (screen == NULL) ? -1 : screen->stream_read(screen->cookie);
}

int main(int argc, char **argv)
{
	set_description("terminal");
	const bool later = argc > 1 && strcmp(argv[1], "--later") == 0;
	argc -= later;
	argv += later;
	if (argc < 2 || !auth_init_connect())
	{
		return 1;
	}
	vfs_files_for_libc(); // (to look for the program)
	const char *slash = strrchr(argv[1], '/'); // (its name, without where it is)
	const thing when_needed = {
		.stream_read = read_char,
		.stream_write = write_char,
		.stream_write_string = write_string,
	};
	title = slash ? slash + 1 : argv[1];
	if (!later && !make_console())
	{
		printf("TERMINAL: couldn't create a console\n");
		return 1;
	}
	__libc_set_default_output(&when_needed);
	program p;
	char path[PROGRAM_PATH_MAX];
	if (!program_run(argv[1], argc - 1, &argv[1], 0, &p)
		&& (!program_find(argv[1], path) || !program_run(path, argc - 1, &argv[1], 0, &p)))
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
	fflush(stdout);
	if (screen == NULL)
	{
		return 0; // (it never printed anything)
	}
	printf("\n(Press Enter to close this)\n");
	int c;
	do
	{
		c = getchar();
	} while (c != '\n' && c != '\r' && c != EOF);
	return 0;
}
