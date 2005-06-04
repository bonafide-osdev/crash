#define CRASH_VERSION	"0.1"

#define MAX_PROMPT_LENGTH	512
#define MAX_COMMAND_LENGTH	4096
#define MAX_COMMANDS		128
#define MAX_COMMANDNAME_LENGTH	32
#define MAX_COMMANDDESC_LENGTH	128
#define MAX_ARGUMENTS		8
#define MAX_ARGUMENT_LENGTH	MAX_COMMAND_LENGTH

#include "os.h"
#include "diag.h"
#include "stdlib.h"
#include "string.h"
#include "errno.h"
#include "console/console.h"
#include "threads.h"
#include "ramdisk/ramdisk.h"
#include "vfs/vfs.h"

#define printf	dprintf
typedef int(*crash_cmdcallback)(int argc, char **argv);

static char prompt[MAX_PROMPT_LENGTH];
static char commandline[MAX_COMMAND_LENGTH];
static char argbuf[MAX_ARGUMENTS][MAX_ARGUMENT_LENGTH];
static char *args[MAX_ARGUMENTS];
static int numargs = 0;
static u8 done = 0;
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
	printf("%s", prompt);
}

static void get_command(void)
{
	int c;
	size_t len = 0;
	commandline[0] = '\0';
	while (1)
	{
		c = getchar();
		if(c == 0){
			yield();
		}
		else if (c == '\b')
		{
			if (len > 0)
			{
				commandline[--len] = '\0';
				printf("\b");
			}
		}
		else if (c == '\n' || c == '\r' || c == EOF)
		{
			printf("\n");
			break;
		}
		else if (len < MAX_COMMAND_LENGTH - 1)
		{
			commandline[len++] = (char)c;
			commandline[len] = '\0';
			printf("%c",(char)c);
		}
	}
}

static void parse_command(void)
{
	// The command ends at the first space or tab outside double quotes. In
	// it \\, \<space>, \<tab> and \" stand for the character and \n for a
	// newline; the quotes are kept
	size_t in, out = 0;
	bool quoted = false;
	for (in = 0; commandline[in] != '\0' && (quoted || (commandline[in] != ' ' && commandline[in] != '\t')); in++)
	{
		char c = commandline[in];
		char next = commandline[in + 1];
		if (c == '\\' && (next == '\\' || next == ' ' || next == '\t' || next == '"' || next == 'n'))
		{
			in++;
			c = (next == 'n') ? '\n' : next;
		}
		else if (c == '"')
		{
			quoted = !quoted;
		}
		commandline[out++] = c;
	}
	// The arguments follow, split at spaces and tabs outside double quotes (none
	// when nothing follows the command; past MAX_ARGUMENTS the rest stays in the
	// last). In them \\, \", \<space>, \<tab> and \n are a backslash, a
	// quote, a space, a tab and a newline; the quotes go
	const char *from = (commandline[in] == ' ' || commandline[in] == '\t') ? &commandline[in + 1] : "";
	const char *argstring = from;
	size_t a = 0;
	numargs = 0;
	quoted = false;
	for (; *from != '\0'; from++)
	{
		char c = *from;
		if (c == '\\' && (from[1] == '\\' || from[1] == '"' || from[1] == ' ' || from[1] == '\t' || from[1] == 'n'))
		{
			from++;
			c = (*from == 'n') ? '\n' : *from;
		}
		else if (c == '"')
		{
			quoted = !quoted;
			continue;
		}
		else if ((c == ' ' || c == '\t') && !quoted && numargs < MAX_ARGUMENTS - 1)
		{
			args[numargs][a] = '\0';
			numargs++;
			a = 0;
			continue;
		}
		args[numargs][a++] = c;
	}
	args[numargs][a] = '\0';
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
		printf("Command not found: %s\n", commandline);
		//printf(commandline);
	}
}

void entry(void)
{
	int idx;
	for (idx = 0; idx < MAX_ARGUMENTS; idx++)
	{
		args[idx] = argbuf[idx];
	}
	console *our_console;
	size_2d console_size;
	ramdisk_request_header header;
	thread_num console_thread = { INVALID_PID, INVALID_TID };
	thread_num lconsole_thread = { INVALID_PID, INVALID_TID };
	thread_num target_thread = { INVALID_PID, INVALID_TID };

	do
	{
		console_thread = find_ipc_name("console");
		yield();
	} while (console_thread.pid == INVALID_PID);

	console_size.x = 80;
	console_size.y = 25;
	our_console = console_create(console_size, "tty1");

	set_default_console(our_console);

	do
	{
		target_thread = find_ipc_name("ramdisk");
		yield();
	} while (target_thread.pid == INVALID_PID);
	header.blocksize = 512;
	header.size = 20;
	ramdisk_send_request(target_thread, CODE_ramdisk_create, header, "rd0", 4);

	// show our console on the screen
	do
	{
		lconsole_thread = find_ipc_name("lconsole");
		yield();
	} while (lconsole_thread.pid == INVALID_PID);
	send_ipc(lconsole_thread, CODE_connect_console, &our_console->id, sizeof(our_console->id), NULL, 0);

	printf("crash %s started\n", CRASH_VERSION);
	register_cmds();
	strcpy(prompt, "$");

	do
	{
		prompt_display();
		get_command();
		parse_command();
		run_command();
		yield();
	} while (!done);

	printf("Hanging up...\n");
}
