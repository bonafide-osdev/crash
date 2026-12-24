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
		char data[1024];
		size_t got;
		FILE *file = fopen(filename[idx], "r");
		if (file == NULL)
		{
			printf("Error Reading file: %s (%s)\n", filename[idx], strerror(errno));
			continue;
		}
		while ((got = fread(data, 1, sizeof(data), file)) > 0)
		{
			fwrite(data, 1, got, stdout);
		}
		if (ferror(file))
		{
			printf("Error Reading file: %s\n", filename[idx]);
		}
		fclose(file);
	}
	return 0;
}

static void print_packet(const char *data, int length, u32 ip, u16 port)
{
	printf("%u.%u.%u.%u:%u said: ", (unsigned)(ip >> 24), (unsigned)(ip >> 16) & 0xFF,
		(unsigned)(ip >> 8) & 0xFF, (unsigned)ip & 0xFF, port);
	fwrite(data, 1, length, stdout);
	printf("\n");
}

static char udp_data[NET_UDP_MAX];

// Send some text with UDP, and print the answer
static int cmd_send(int count, char **arg)
{
	u32 ip = 0;
	u16 port, from;
	int got;
	unsigned long theirs = (count == 3) ? strtoul(arg[1], NULL, 10) : 0;
	if (count != 3 || !udp_address(arg[0], &ip) || theirs == 0 || theirs > 0xFFFF)
	{
		printf("Usage: send ADDRESS PORT TEXT\n");
		return 1;
	}
	port = udp_open(0);
	if (port == 0 || !udp_send(port, ip, theirs, arg[2], strlen(arg[2])))
	{
		printf("Couldn't send it\n");
	}
	else if ((got = udp_recv(port, udp_data, sizeof(udp_data), 300, &ip, &from)) < 0)
	{
		printf("No answer\n");
	}
	else
	{
		print_packet(udp_data, got, ip, from);
	}
	if (port != 0)
	{
		udp_close(port);
	}
	return 0;
}

// Print the next packet that comes to a UDP port, and send it back
static int cmd_listen(int count, char **arg)
{
	u32 ip;
	u16 from;
	int got;
	unsigned long port = (count == 1) ? strtoul(arg[0], NULL, 10) : 0;
	if (port == 0 || port > 0xFFFF)
	{
		printf("Usage: listen PORT\n");
		return 1;
	}
	if (udp_open(port) == 0)
	{
		printf("Couldn't have that port\n");
		return 1;
	}
	got = udp_recv(port, udp_data, sizeof(udp_data), 3000, &ip, &from);
	if (got < 0)
	{
		printf("Nothing came\n");
	}
	else
	{
		print_packet(udp_data, got, ip, from);
		udp_send(port, ip, from, udp_data, got);
	}
	udp_close(port);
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
	register_command("send", "Sends text with UDP: send ADDRESS PORT TEXT", cmd_send);
	register_command("listen", "Waits for a UDP packet, and answers it: listen PORT", cmd_listen);
	register_command("crash", "Crashes", cmd_crash);
}
