#include "shared.h"
#include "time.h"
#include "os.h"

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
			printf("%s", msg[idx]);
		}
	}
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

// In pages, or with -k in KiB
static int cmd_meminfo(int count, char **mode)
{
	size_t used, free_mem, total;

	used = (shared_page->mem_total - shared_page->mem_free);
	free_mem = shared_page->mem_free;
	total = shared_page->mem_total;
	if (count > 0 && !strcmp(mode[0], "-k"))
	{
		used *= 4;
		free_mem *= 4;
		total *= 4;
	}
	printf("Used: %u\nFree: %u\nTotal: %u\n", (unsigned)used, (unsigned)free_mem, (unsigned)total);
	return 0;
}

static int cmd_crash(int discard1, char **discard2)
{
	(void)discard1;
	(void)discard2;
	reset_cpu();
}

// The kernel's own memory report, on its debug output
static int cmd_kmeminfo(int discard1, char **discard2)
{
	(void)discard1;
	(void)discard2;
	print_mem_info();
	return 0;
}

// The kernel's shared page: threads, memory (in pages, or with -k in KiB)
// and time
static int cmd_kerninfo(int count, char **mode)
{
	size_t used, free_mem, total;
	thread_num thread;

	used = (shared_page->mem_total - shared_page->mem_free);
	free_mem = shared_page->mem_free;
	total = shared_page->mem_total;
	thread = shared_page->current_thread;
	if (count > 0 && !strcmp(mode[0], "-k"))
	{
		used *= 4;
		free_mem *= 4;
		total *= 4;
	}
	printf("-Threads-\nCurrent: %X:%X\nContext Switches: %u\nThread Switches: %u\n\n-Memory-\nUsed: %u\nFree: %u\nTotal: %u\n\nTime: %u\n\n",
		(unsigned)thread.pid, (unsigned)thread.tid,
		(unsigned)shared_page->context_switches, (unsigned)shared_page->thread_switches,
		(unsigned)used, (unsigned)free_mem, (unsigned)total,
		(unsigned)shared_page->time);
	return 0;
}

// (svn r735)
static int cmd_modules(int discard1, char **discard2)
{
	unsigned i = 0;
	char name[256];
	size_t size;
	(void)discard1;
	(void)discard2;

	// (index 0 is the kernel's command line)
	while(get_module_name(i, name, sizeof(name), &size)) {
		printf("Module %s, ", name);	// (svn's left the name out)
		if (size == 0)
			printf("already loaded\n");
		else
			printf("of size %u\n", (unsigned)size);

		i++;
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

static int cmd_open(int filecount, char **filename)
{
	int idx;
	if (filecount < 1)
	{
		printf("Missing file argument\n");
		return 1;
	}
	printf("Opening %i files\n", filecount);
	for (idx = 0; idx < filecount; idx++)
	{
		vfs_object *file = vfs_open(filename[idx],(mimetype_t){0,0},3); // attempt to open file RW
		if (!file)
		{
			printf("Error Opening file: %s\n", strerror(errno));
		}
		free(file);	// (nothing reads it yet)
	}
	printf("Done\n");
	return 0;
}

static int cmd_read(int filecount, char **filename)
{
	int idx;
	char data[100];
	if (filecount < 1)
	{
		printf("Missing file argument\n");
		return 1;
	}
	printf("Reading %i files\n", filecount);
	for (idx = 0; idx < filecount; idx++)
	{
		vfs_object* vfo = vfs_open(filename[idx],(mimetype_t){0,0},3); // attempt to open file RW
		if( !vfo )
		{
			printf("Error Opening file: %s\n", strerror(errno));
		}else{
			// (from the start of the file, svn r745)
			int got = vfs_read(vfo,data,0,11);
			if( !got )
			{
				printf("Error Reading file: %s\n", strerror(errno));
			}else{
				// (svn's read into vfo itself, and printed it unterminated)
				data[got] = '\0';
				printf("File starts:'%s'\n",data);
			}
		}
		free(vfo);	// (its data isn't freed: nothing closes files yet)
	}
	printf("Done\n");
	return 0;
}

static void register_cmds(void)
{
	register_command("killme", "Exits crash", cmd_killme);
	register_command("dragon88", "Try it.", cmd_dragon88);
	register_command("echo", "Echos any arguments", cmd_echo);
	register_command("list", "Echos any arguments, with a newline after each", cmd_list);
	register_command("meminfo", "Prints memory information", cmd_meminfo);
	register_command("crash", "Reboots the machine", cmd_crash);
	register_command("kerninfo", "Prints all the kernel information we can get", cmd_kerninfo);
	register_command("kmeminfo", "Prints memory usage information from the kernel", cmd_kmeminfo);
	register_command("modules", "Prints multiboot module information", cmd_modules);
	register_command("time", "Prints the current time", cmd_time);
	register_command("help", "Prints this help message", cmd_help);
	register_command("open", "opens a file", cmd_open);
	register_command("read", "reads a file", cmd_read);
}
