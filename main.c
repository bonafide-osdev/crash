#define CRASH_VERSION	"0.0"

#define MAX_PROMPT_LENGTH	512
#define MAX_COMMAND_LENGTH	4096
#define MAX_COMMANDS		128
#define MAX_COMMANDNAME_LENGTH	32

#include "os.h"
#include "diag.h"
//#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "console.h"
#include "threads.h"
#include "ramdisk/ramdisk.h"

#define printf	dprintf
typedef int(*crash_cmdcallback)(const char *);

static char prompt[MAX_PROMPT_LENGTH];
static char commandline[MAX_COMMAND_LENGTH];
static char args[MAX_COMMAND_LENGTH];
static u8 done = 0;
static int numcommands = 0;
static char commandstr[MAX_COMMANDS][MAX_COMMANDNAME_LENGTH];
static crash_cmdcallback command[MAX_COMMANDS];

#include "cmds.c"

static int register_command(const char *name, crash_cmdcallback func)
{
	if (numcommands >= MAX_COMMANDS || strlen(name) >= MAX_COMMANDNAME_LENGTH)
	{
		return 1;
	}
	strcpy(commandstr[numcommands], name);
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
			i_give_up();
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
	size_t idx;
	size_t len = strlen(commandline);
	u8 escaped = 0;
	for (idx = 0; idx < len; idx++)
	{
		if (commandline[idx] == '\\')
		{
			escaped = true;
		}
		else if (commandline[idx] == ' ' && !escaped)
		{
			break;
		}
		else
		{
			escaped = false;
		}
	}
	if (idx < len)
	{
		// The arguments are what follows the space
		commandline[idx] = '\0';
		strcpy(args, &commandline[idx + 1]);
	}
	else
	{
		args[0] = '\0';
	}
	// \n in the arguments is a newline
	size_t out = 0;
	escaped = false;
	for (idx = 0; args[idx] != '\0'; idx++)
	{
		if (args[idx] == '\\' && !escaped)
		{
			escaped = true;
			continue;
		}
		if (escaped && args[idx] == 'n')
		{
			args[out++] = '\n';
		}
		else
		{
			if (escaped)
				args[out++] = '\\';
			args[out++] = args[idx];
		}
		escaped = false;
	}
	if (escaped)
		args[out++] = '\\';
	args[out] = '\0';
}

static void run_command(void)
{
	int idx;
	for (idx = 0; idx < numcommands; idx++)
	{
		if (!strcmp(commandline, commandstr[idx]))
		{
			command[idx](args);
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
	console *our_console;
	size_2d console_size;
	ramdisk_request_header header;
	thread_num console_thread = { INVALID_PID, INVALID_TID };
	thread_num target_thread = { INVALID_PID, INVALID_TID };

	do
	{
		console_thread = find_ipc_name("console");
		i_give_up();
	} while (console_thread.pid == INVALID_PID);

	console_size.x = 80;
	console_size.y = 25;
	our_console = console_create(console_size, "tty1");

	set_default_console(our_console);

	do
	{
		target_thread = find_ipc_name("ramdisk");
		i_give_up();
	} while (target_thread.pid == INVALID_PID);
	header.blocksize = 512;
	header.size = 20;
	(void)header;	// (svn r387: not sent for now)
	//ramdisk_send_request(target_thread, CODE_ramdisk_create, header, "rd0", 4);

	// show our console on the screen
	do
	{
		target_thread = find_ipc_name("lconsole");
		i_give_up();
	} while (target_thread.pid == INVALID_PID);
	send_ipc(target_thread, CODE_connect_console, &our_console->id, sizeof(our_console->id), NULL, 0);

	printf("crash %s started\n", CRASH_VERSION);
	register_command("killme", cmd_killme);
	register_command("dragon88", cmd_dragon88);
	register_command("echo", cmd_echo);
	strcpy(prompt, ":>");

	do
	{
		prompt_display();
		get_command();
		parse_command();
		run_command();
		i_give_up();
	} while (!done);
}
