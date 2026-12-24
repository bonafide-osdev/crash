#include "time.h"

static int cmd_killme(int discard1, char **discard2)
{
	(void)discard1;
	(void)discard2;
	done = true;
	return 0;
}

// Once for each argument
static int cmd_dragon88(int count, char **discard1)
{
	int idx;
	(void)discard1;
	for (idx = 0; idx < count + 1; idx++)
	{
		printf("THE MAKER!!\n");
	}
	return 0;
}

static int cmd_echo(int count, char **msg)
{
	int idx;
	for (idx = 0; idx < count; idx++)
	{
		if (msg[idx])
		{
			printf("%s%s", (idx > 0) ? " " : "", msg[idx]);
		}
	}
	printf("\n");
	return 0;
}

static int cmd_list(int count, char **msg)
{
	int idx;
	for (idx = 0; idx < count; idx++)
	{
		if (msg[idx])
		{
			printf("%s\n", msg[idx]);
		}
	}
	return 0;
}

static int cmd_time(int discard1, char **discard2)
{
	time_t thetime;
	(void)discard1;
	(void)discard2;

	time(&thetime);

	printf("time: %s", ctime(&thetime));

	return 0;
}

static int cmd_help(int discard1, char **discard2)
{
	int idx;
	(void)discard1;
	(void)discard2;
	printf("Available Commands:\n");
	for (idx = 0; idx < numcommands; idx++)
	{
		printf("%s\t\t%s\n", commandstr[idx], commanddesc[idx]);
	}
	return 0;
}

// Start another program, which is this one's user's too
static int cmd_run(int count, char **name)
{
	int idx;
	if (count < 1)
	{
		printf("Missing program argument\n");
		return 1;
	}
	for (idx = 0; idx < count; idx++)
	{
		printf(program_start(name[idx], 0) ? "Started %s\n" : "Couldn't start %s\n", name[idx]);
	}
	return 0;
}

// Print files
static int cmd_read(int filecount, char **filename)
{
	int idx;
	if (filecount < 1)
	{
		printf("Missing file argument\n");
		return 1;
	}
	for (idx = 0; idx < filecount; idx++)
	{
		static char data[VFS_FILE_READ_MAX];
		u64 at = 0;
		int got;
		while ((got = vfs_read(filename[idx], at, data, sizeof(data), NULL)) > 0)
		{
			fwrite(data, 1, got, stdout);
			at += got;
		}
		if (got < 0)
		{
			printf("Error Reading file: %s\n", filename[idx]);
		}
	}
	return 0;
}

// Something that programs aren't allowed to do
static int cmd_crash(int discard1, char **discard2)
{
	(void)discard1;
	(void)discard2;
	__asm__ volatile("hlt");
	return 0;
}

static void register_cmds(void)
{
	register_command("killme", "Exits crash", cmd_killme);
	register_command("dragon88", "Try it.", cmd_dragon88);
	register_command("echo", "Echos any arguments", cmd_echo);
	register_command("list", "Echos any arguments, with a newline after each", cmd_list);
	register_command("time", "Prints the current time", cmd_time);
	register_command("help", "Prints this help message", cmd_help);
	register_command("read", "Prints a file", cmd_read);
	register_command("run", "Starts a program", cmd_run);
	register_command("crash", "Crashes", cmd_crash);
}
