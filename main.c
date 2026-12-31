#define CRASH_VERSION	"0.1"

#define MAX_PROMPT_LENGTH	512
#define MAX_COMMAND_LENGTH	4096
#define MAX_ARGUMENTS		(MAX_COMMAND_LENGTH / 2 + 1)	// (a line can't have more, with a space before each)
#define MAX_COMMANDS		128
#define MAX_COMMANDNAME_LENGTH	32
#define MAX_COMMANDDESC_LENGTH	128

#include <errno.h>
#include <pthread.h>
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "sys/os.h"
#include "extra/diag.h"
#include "auth/auth.h"
#include "con/con.h"
#include "loader/start.h"
#include "net/cluster.h"
#include "net/udp.h"
#include "thing/thing.h"
#include "vfs/file.h"

typedef int(*crash_cmdcallback)(int argc, char **argv);

static char prompt[MAX_PROMPT_LENGTH];
static char commandline[MAX_COMMAND_LENGTH];
static char argbuf[MAX_COMMAND_LENGTH + 1];	// (all of them)
static char *args[MAX_ARGUMENTS];
static int numargs = 0;
static bool done = false;
static int numcommands = 0;
static char commandstr[MAX_COMMANDS][MAX_COMMANDNAME_LENGTH];
static char commanddesc[MAX_COMMANDS][MAX_COMMANDDESC_LENGTH];
static crash_cmdcallback command[MAX_COMMANDS];

// (cmds.c registers its commands with it)
static int register_command(const char *name, const char *desc, crash_cmdcallback func);

#include "cmds.c"

static int register_command(const char *name, const char *desc, crash_cmdcallback func)
{
	if (numcommands >= MAX_COMMANDS || strlen(name) >= MAX_COMMANDNAME_LENGTH
		|| strlen(desc) >= MAX_COMMANDDESC_LENGTH)
	{
		return 1;
	}
	strcpy(commandstr[numcommands], name);
	strcpy(commanddesc[numcommands], desc);
	command[numcommands] = func;
	numcommands++;
	return 0;
}

static void prompt_display(void)
{
	// (it says which directory it's in, unless that's the first one)
	char directory[256];
	if (getcwd(directory, sizeof(directory)) == NULL || strcmp(directory, "/") == 0)
	{
		directory[0] = '\0';
	}
	printf("%s%s", directory, prompt);
	fflush(stdout);
}

static void get_command(void)
{
	int c;
	size_t len = 0;
	commandline[0] = '\0';
	while (1)
	{
		c = getchar();
		if (c == '\b')
		{
			if (len > 0)
			{
				commandline[--len] = '\0';
				printf("\b");
				fflush(stdout);
			}
		}
		else if (c == '\n' || c == '\r' || c == EOF)
		{
			printf("\n");
			break;
		}
		else if (c >= ' ' && c <= '~' && len < MAX_COMMAND_LENGTH - 1)
		{
			commandline[len++] = (char)c;
			commandline[len] = '\0';
			printf("%c",(char)c);
			fflush(stdout);
		}
	}
}

static const char *skip_spaces(const char *from)
{
	return from + strspn(from, " \t");
}

static void parse_command(void)
{
	// The command ends at the first space or tab outside quotes. In
	// it (but not in single ones) \\, \<space>, \<tab> and \" stand for the character and \n for a
	// newline; the quotes are kept
	size_t in, out = 0;
	char quoted = '\0'; // (which sort it's in)
	for (in = 0; commandline[in] != '\0' && (quoted || (commandline[in] != ' ' && commandline[in] != '\t')); in++)
	{
		char c = commandline[in];
		char next = commandline[in + 1];
		if (quoted != '\'' && c == '\\' && (next == '\\' || next == ' ' || next == '\t' || next == '"' || next == 'n'))
		{
			in++;
			c = (next == 'n') ? '\n' : next;
		}
		else if (quoted ? c == quoted : (c == '"' || c == '\''))
		{
			quoted = quoted ? '\0' : c;
		}
		commandline[out++] = c;
	}
	// The arguments follow, split at any number of spaces and tabs outside quotes (none
	// when nothing follows the command). In them \\, \", \<space>, \<tab> and \n are a backslash, a
	// quote, a space, a tab and a newline; the quotes go
	const char *from = skip_spaces(&commandline[in]);
	const char *argstring = from;
	size_t a = 0;
	numargs = 0;
	args[0] = argbuf;
	quoted = '\0';
	for (; *from != '\0'; from++)
	{
		char c = *from;
		if (quoted != '\'' && c == '\\' && (from[1] == '\\' || from[1] == '"' || from[1] == ' ' || from[1] == '\t' || from[1] == 'n'))
		{
			from++;
			c = (*from == 'n') ? '\n' : *from;
		}
		else if (quoted ? c == quoted : (c == '"' || c == '\''))
		{
			quoted = quoted ? '\0' : c;
			continue;
		}
		else if ((c == ' ' || c == '\t') && !quoted)
		{
			if (*skip_spaces(from) == '\0')
			{
				break;
			}
			from = skip_spaces(from) - 1;
			argbuf[a++] = '\0';
			args[++numargs] = &argbuf[a];
			continue;
		}
		argbuf[a++] = c;
	}
	argbuf[a] = '\0';
	if (argstring[0] != '\0')	// (no arguments when there is nothing after the command)
	{
		numargs++;
	}
	commandline[out] = '\0';
}

static void run_command(void)
{
	int idx;
	for (idx = 0; idx < numcommands; idx++)
	{
		if (!strcmp(commandline, commandstr[idx]))
		{
			command[idx](numargs, args);
			break;
		}
	}
	if (idx == numcommands)
	{
		// It could be a program
		static char *arg[MAX_ARGUMENTS + 1];
		arg[0] = commandline;
		for (idx = 0; idx < numargs; idx++)
		{
			arg[idx + 1] = args[idx];
		}
		if (!run_here(0, numargs + 1, arg))
		{
			printf("Command not found: %s\n", commandline);
		}
	}
}

int main(void)
{
	set_description("crash");
	if (!auth_init_connect())
	{
		return 1;
	}
	// (it's whoever started us that sees it)
	con *our_console = con_create("crash", (size_2d){ 80, 24 });
	thing *screen = (our_console == NULL) ? NULL : con_to_thing(our_console);
	if (screen == NULL)
	{
		printf("CRASH: couldn't create a console\n");
		return 1;
	}
	__libc_set_default_output(screen);
	vfs_files_for_libc();
	auth_restore_lock_time();

	printf("crash %s started\n", CRASH_VERSION);
	register_cmds();
	strcpy(prompt, "$");

	do
	{
		prompt_display();
		get_command();
		parse_command();
		if (commandline[0] != '\0')
		{
			run_command();
		}
	} while (!done);

	printf("Hanging up...\n");
	return 0;
}
