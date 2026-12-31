#include "time.h"
#include "devmgr/devmgr.h"
#include <sys/stat.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <limits.h>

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

// Starting other programs, which are this one's user's too.
//
// They're in the directories that PATH says, perhaps with a .bin after their name. (Or it's one that loader has,
// or its whole path)
#define PATH "/bfos/progs:/tools/bin"

// Start one. arg[0] is its name. (What it prints is for p, if that isn't NULL.) host is which
// machine it's on: 0 is this one
static bool find_and_run(u32 host, int count, char **arg, program *p)
{
	char path[PROGRAM_PATH_MAX];
	if (program_run_on(host, arg[0], count, arg, 0, p))
	{
		return true;
	}
	return program_find(arg[0], path)
		&& program_run_on(host, path, count, arg, 0, p);
}

// Run one here, and wait for it to end. false: there isn't one
static bool run_here(u32 host, int count, char **arg)
{
	program p;
	if (!find_and_run(host, count, arg, &p))
	{
		return false;
	}
	int status = program_wait(&p);
	if (status == PROGRAM_CRASHED)
	{
		printf("%s stopped without saying why\n", arg[0]);
	}
	else if (status != 0 && status != PROGRAM_STOPPED)
	{
		printf("(%s returned %d)\n", arg[0], status);
	}
	return true;
}

// What run and new have started, which can be moved to other machines. (Each has a thread that waits for it to end)
struct job
{
	cap_id process; // (0: there isn't one)
	u32 pid;
	char name[32];
	char machine[9]; // where it is, if we've moved it
};
#define MAX_JOBS 16
#define JOB_STACK 0x4000
static struct job jobs[MAX_JOBS];
static pthread_mutex_t jobs_lock = PTHREAD_MUTEX_INITIALIZER;

static void *watch_job(void *param)
{
	struct job *j = param;
	char nothing[4];
	cap_id process = j->process;
	ipc_recv(&process, nothing, sizeof(nothing), NULL, 0, true); // (it never says anything, so it's ended)
	pthread_mutex_lock(&jobs_lock);
	cap_destroy(j->process);
	j->process.id = 0;
	pthread_mutex_unlock(&jobs_lock);
	return NULL;
}

static void add_job(const program *p, const char *name)
{
	pthread_t thread;
	pthread_attr_t attr;
	struct job *j = NULL;
	pthread_attr_init(&attr);
	pthread_attr_setstacksize(&attr, JOB_STACK);
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	pthread_mutex_lock(&jobs_lock);
	for (int idx = 0; idx < MAX_JOBS && j == NULL; idx++)
	{
		j = (jobs[idx].process.id == 0) ? &jobs[idx] : NULL;
	}
	if (j != NULL)
	{
		*j = (struct job){ .process = p->process, .pid = p->pid };
		snprintf(j->name, sizeof(j->name), "%s", name);
	}
	if (j == NULL || pthread_create(&thread, &attr, watch_job, j) != 0)
	{
		// (it runs, but it isn't in the list)
		cap_destroy(p->process);
		if (j != NULL)
		{
			j->process.id = 0;
		}
	}
	pthread_mutex_unlock(&jobs_lock);
}

// Start one that has a console of its own
static bool run_apart(const char *name, int count, char **arg)
{
	char path[PROGRAM_PATH_MAX];
	program p;
	program_details d = { .name = name, .count = count, .arguments = arg, .environment = environ, .files = "", .apart = true };
	bool ok = program_run_with(&d, &p);
	if (!ok && program_find(arg[0], path))
	{
		d.name = path;
		ok = program_run_with(&d, &p);
	}
	if (ok)
	{
		add_job(&p, arg[0]);
	}
	return ok;
}

static int cmd_run(int count, char **arg)
{
	if (count < 1)
	{
		printf("Usage: run PROGRAM [ARGUMENTS]\n");
		return 1;
	}
	printf(run_apart(arg[0], count, arg) ? "Started %s\n" : "Couldn't start %s\n", arg[0]);
	return 0;
}

// The same, but with a console of its own
static int cmd_new(int count, char **arg)
{
	static char name[] = "terminal";
	static char *all[MAX_ARGUMENTS + 1] = { name };
	if (count < 1)
	{
		printf("Usage: new PROGRAM [ARGUMENTS]\n");
		return 1;
	}
	for (int idx = 0; idx < count; idx++)
	{
		all[idx + 1] = arg[idx];
	}
	// (if this one's in a window, so's that)
	const char *terminal = (getenv(CONSOLE_PLACE) != NULL) ? name : "/bfos/progs/terminal.bin";
	printf(run_apart(terminal, count + 1, all) ? "%s has a new terminal\n" : "Couldn't make a terminal for %s\n", arg[0]);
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

// Print where a link goes
static void print_link(const char *path, const char *name)
{
	char whole[PATH_MAX], to[PATH_MAX];
	const int length = snprintf(whole, sizeof(whole), "%s/%s", path, name);
	const ssize_t got = (length < (int)sizeof(whole)) ? readlink(whole, to, sizeof(to)) : -1;
	printf("%10s  %s -> %.*s\n", "link", name, (got > 0) ? (int)got : 0, to);
}

// Print what's in a directory. false: it isn't there
static bool print_directory(const char *path)
{
	static vfs_file_entry entries[8];
	u32 first = 0;
	int count, idx;
	while ((count = vfs_list(path, first, entries, 8)) > 0)
	{
		for (idx = 0; idx < count; idx++)
		{
			const vfs_file_entry *e = &entries[idx];
			if (e->directory == VFS_ENTRY_LINK)
			{
				print_link(path, e->name);
			}
			else if (e->directory)
			{
				printf("%10s  %s/\n", "", e->name);
			}
			else
			{
				printf("%10llu  %s\n", (unsigned long long)e->size, e->name);
			}
		}
		first += count;
	}
	return count == 0;
}

static int cmd_ls(int count, char **arg)
{
	const char *path = (count > 0) ? arg[0] : ".";
	if (!print_directory(path))
	{
		printf("There isn't a %s\n", path);
	}
	return 0;
}

static const char *user_name(u32 user, char name[32])
{
	if (!auth_get_user_name(user, name))
	{
		snprintf(name, 32, "user %u", (unsigned)user);
	}
	return name;
}

// Say who can use a file
static int print_shares(const char *path)
{
	static vfs_share shares[VFS_SHARES_MAX];
	char name[32];
	struct stat s;
	const int count = vfs_get_shares(path, shares, VFS_SHARES_MAX);
	if (count < 0 || stat(path, &s) != 0)
	{
		printf("Can't tell who can use %s (%s)\n", path, strerror(errno));
		return 1;
	}
	printf("%s is %s's. Everyone else: %s\n", path, user_name(s.st_uid, name),
		(s.st_mode & 2) ? "write" : (s.st_mode & 4) ? "read" : "no");
	for (int i = 0; i < count; i++)
	{
		const u32 may = shares[i].may;
		printf("  %s: %s%s\n", user_name(shares[i].user, name), (may & VFS_SHARE_WRITE) ? "write" : (may & VFS_SHARE_READ) ? "read" : "no",
			(may & VFS_SHARE_NEW) ? ", and what's made in it" : "");
	}
	return 0;
}

// lock [after NUMBER [seconds] | never]
static int cmd_lock(int count, char **arg)
{
	if (count == 0)
	{
		return con_lock() ? 0 : 1;
	}
	const bool never = (count == 1 && strcmp(arg[0], "never") == 0);
	const bool seconds = (count == 3 && strcmp(arg[2], "seconds") == 0);
	const unsigned long number = (!never && count >= 2) ? strtoul(arg[1], NULL, 10) : 0;
	if (!never && (strcmp(arg[0], "after") != 0 || (count != 2 && !seconds) || number == 0 || number > 1000000))
	{
		u32 now;
		printf("Usage: lock [after MINUTES | after NUMBER seconds | never]\n");
		if (auth_get_lock_time(0, &now))
		{
			printf((now == 0) ? "Your screens don't lock by themselves\n" : "Yours lock after %u:%02u minutes\n", (unsigned)now / 60, (unsigned)now % 60);
		}
		return 1;
	}
	const u32 after = seconds ? number : number * 60;
	if (!auth_set_lock_time(after))
	{
		printf("auth wouldn't change that\n");
		return 1;
	}
	if (!auth_save_lock_time(after))
	{
		printf("That's only until the computer stops, as it can't be kept in /home (%s)\n", strerror(errno));
	}
	return 0;
}

static int cmd_share(int count, char **arg)
{
	static vfs_share shares[VFS_SHARES_MAX + 1];
	struct stat s;
	if (count == 1)
	{
		return print_shares(arg[0]);
	}
	const bool write = (count == 3 && strcmp(arg[2], "write") == 0), read = write || (count == 3 && strcmp(arg[2], "read") == 0);
	if (count != 3 || (!read && strcmp(arg[2], "no") != 0))
	{
		printf("Usage: share FILE [USER read|write|no]\n");
		return 1;
	}
	const u32 user = auth_find_user(arg[1]);
	if (user == 0)
	{
		printf("There isn't a user called %s\n", arg[1]);
		return 1;
	}
	int has = vfs_get_shares(arg[0], shares, VFS_SHARES_MAX), at = 0;
	if (has < 0 || stat(arg[0], &s) != 0)
	{
		printf("Can't share %s (%s)\n", arg[0], strerror(errno));
		return 1;
	}
	while (at < has && shares[at].user != user)
	{
		at++;
	}
	if (read)
	{
		const bool use = S_ISDIR(s.st_mode) || (s.st_mode & 0100);
		shares[at] = (vfs_share){ .user = user, .may = VFS_SHARE_READ | (write ? VFS_SHARE_WRITE : 0) | (use ? VFS_SHARE_USE : 0)
			| (S_ISDIR(s.st_mode) ? VFS_SHARE_NEW : 0) };
		has += (at == has);
	}
	else if (at < has)
	{
		shares[at] = shares[--has];
	}
	if (!vfs_set_shares(arg[0], shares, has))
	{
		printf("Can't share %s (%s)\n", arg[0], strerror(errno));
		return 1;
	}
	return print_shares(arg[0]);
}

static int cmd_rename(int count, char **arg)
{
	if (count != 2)
	{
		printf("Usage: rename FROM TO\n");
		return 1;
	}
	if (rename(arg[0], arg[1]) != 0)
	{
		printf("Couldn't rename %s (%s)\n", arg[0], strerror(errno));
	}
	return 0;
}

static int cmd_link(int count, char **arg)
{
	if (count != 2)
	{
		printf("Usage: link TO NAME\n");
		return 1;
	}
	if (symlink(arg[0], arg[1]) != 0)
	{
		printf("Couldn't make %s (%s)\n", arg[1], strerror(errno));
	}
	return 0;
}

static int cmd_cd(int count, char **arg)
{
	const char *path = (count > 0) ? arg[0] : "/";
	if (chdir(path) != 0)
	{
		printf("Can't go to %s (%s)\n", path, strerror(errno));
	}
	return 0;
}

static int cmd_sync(int discard1, char **discard2)
{
	(void)discard1;
	(void)discard2;
	if (!vfs_sync())
	{
		printf("Some of what's been written might not be safe\n");
	}
	return 0;
}

static int cmd_mounts(int discard1, char **discard2)
{
	vfs_mount mount;
	u32 idx;
	(void)discard1;
	(void)discard2;
	for (idx = 0; vfs_mounts(idx, &mount, 1) == 1; idx++)
	{
		char name[20];
		snprintf(name, sizeof(name), ":%s:", mount.name);
		printf("%-10s  %-8s  %-9s", name, mount.type, mount.writable ? "writable" : "read-only");
		if (mount.size > 0)
		{
			printf("  %8llu KiB", (unsigned long long)(mount.size / 1024));
		}
		if (mount.whole != 0)
		{
			printf("  (part of disk %u)", (unsigned)mount.whole);
		}
		printf("\n");
	}
	return 0;
}

// Copy the rest of one file into another. false: it didn't work
static bool copy_all(FILE *from, FILE *to)
{
	char data[1024];
	size_t got;
	while ((got = fread(data, 1, sizeof(data), from)) > 0)
	{
		if (fwrite(data, 1, got, to) < got)
		{
			return false;
		}
	}
	return !ferror(from);
}

static int cmd_copy(int count, char **name)
{
	if (count != 2)
	{
		printf("Usage: copy FROM TO\n");
		return 1;
	}
	FILE *from = fopen(name[0], "rb");
	FILE *to = (from != NULL) ? fopen(name[1], "wb") : NULL;
	bool ok = (to != NULL && copy_all(from, to));
	if (to != NULL && fclose(to) != 0)
	{
		ok = false;
	}
	if (!ok)
	{
		printf("Couldn't copy it (%s)\n", strerror(errno));
	}
	if (from != NULL)
	{
		fclose(from);
	}
	return 0;
}

// Put a line of text in a file
static void put_line(int count, char **arg, const char *mode)
{
	FILE *file = (count == 2) ? fopen(arg[0], mode) : NULL;
	if (count != 2)
	{
		printf("Usage: write FILE \"TEXT\" (or append)\n");
	}
	else if (file == NULL || fprintf(file, "%s\n", arg[1]) < 0 || fflush(file) != 0)
	{
		printf("Couldn't write it (%s)\n", strerror(errno));
	}
	if (file != NULL)
	{
		fclose(file);
	}
}

static int cmd_write(int count, char **arg)
{
	put_line(count, arg, "w");
	return 0;
}

static int cmd_append(int count, char **arg)
{
	put_line(count, arg, "a");
	return 0;
}

static int cmd_delete(int count, char **name)
{
	int idx;
	for (idx = 0; idx < count; idx++)
	{
		if (remove(name[idx]) != 0)
		{
			printf("Couldn't delete %s (%s)\n", name[idx], strerror(errno));
		}
	}
	return 0;
}

static int cmd_mkdir(int count, char **name)
{
	int idx;
	for (idx = 0; idx < count; idx++)
	{
		if (mkdir(name[idx], 0777) != 0)
		{
			printf("Couldn't make %s (%s)\n", name[idx], strerror(errno));
		}
	}
	return 0;
}

static int cmd_rmdir(int count, char **name)
{
	int idx;
	for (idx = 0; idx < count; idx++)
	{
		if (rmdir(name[idx]) != 0)
		{
			printf("Couldn't delete %s (%s)\n", name[idx], strerror(errno));
		}
	}
	return 0;
}

static void print_address(u32 ip)
{
	printf("%u.%u.%u.%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16) & 0xFF, (unsigned)(ip >> 8) & 0xFF, (unsigned)ip & 0xFF);
}

// Read "10.0.2.77/24", which has how many bits of it are the network's
static bool read_network(const char *text, u32 *ip, u32 *netmask)
{
	char address[16];
	const char *slash = strchr(text, '/');
	char *end;
	if (slash == NULL || slash[1] < '0' || slash[1] > '9' || (size_t)(slash - text) >= sizeof(address))
	{
		return false;
	}
	memcpy(address, text, slash - text);
	address[slash - text] = '\0';
	const unsigned long bits = strtoul(slash + 1, &end, 10);
	if (*end != '\0' || bits < 1 || bits > 32)
	{
		return false;
	}
	*netmask = 0xFFFFFFFF << (32 - bits);
	return udp_address(address, ip);
}

// Change what one of them does. false: it isn't something that we know
static bool read_change(int count, char **arg, net_device_set *set)
{
	if (count == 2 && strcmp(arg[1], "auto") == 0)
	{
		set->what = net_set_auto;
		return true;
	}
	if (count == 3 && strcmp(arg[1], "dns") == 0)
	{
		set->what = net_set_dns;
		return strcmp(arg[2], "auto") == 0 || udp_address(arg[2], &set->dns);
	}
	if (count >= 3 && count <= 5 && strcmp(arg[1], "address") == 0)
	{
		set->what = net_set_address;
		return read_network(arg[2], &set->ip, &set->netmask) && (count < 4 || udp_address(arg[3], &set->gateway))
			&& (count < 5 || udp_address(arg[4], &set->dns));
	}
	return false;
}

static int change_network(int count, char **arg)
{
	net_device_set set = { 0 };
	const int which = atoi(arg[0]);
	if (which < 1 || !read_change(count, arg, &set))
	{
		printf("Usage: network\n"
			"       network CARD address IP/BITS [GATEWAY [DNS]]\n"
			"       network CARD dns IP     (or auto)\n"
			"       network CARD auto       (ask a DHCP server)\n");
		return 1;
	}
	switch (net_device_change(which - 1, &set))
	{
		case net_udp_ok:
			return 0;
		case net_udp_nothing:
			printf("There's no network card %d\n", which);
			break;
		case net_udp_not_allowed:
			printf("You're not allowed to\n");
			break;
		default:
			printf("It can't be that\n");
			break;
	}
	return 1;
}

// List the network cards, or change one
static int cmd_network(int count, char **arg)
{
	net_device_info info;
	if (count > 0)
	{
		return change_network(count, arg);
	}
	for (u32 i = 0; net_device(i, &info); i++)
	{
		printf("%u: %02x:%02x:%02x:%02x:%02x:%02x ", (unsigned)i + 1, info.mac[0], info.mac[1], info.mac[2],
			info.mac[3], info.mac[4], info.mac[5]);
		if (info.ip == 0)
		{
			printf("has no address yet");
		}
		else
		{
			print_address(info.ip);
		}
		if (info.gateway != 0)
		{
			printf(", through ");
			print_address(info.gateway);
		}
		if (info.dns != 0)
		{
			printf(", DNS ");
			print_address(info.dns);
		}
		printf("%s\n", info.link_local ? " (there's no DHCP server)" : info.by_hand ? " (by hand)" : "");
	}
	return 0;
}

// What to say that a driver is doing
static const char *driver_state(u32 state)
{
	return (state == devmgr_driver_running) ? "running" : (state == devmgr_driver_starting) ? "starting"
		: (state == devmgr_driver_failed) ? "keeps crashing" : "not needed";
}

static bool find_devmgr(void)
{
	static bool there = false;
	if (!there)
	{
		there = devmgr_init(auth_get_service("devmgr"));
	}
	if (!there)
	{
		printf("You're not allowed to use devmgr, or there isn't one\n");
	}
	return there;
}

// It isn't a driver, but some of the other parts of the system can be too
static int restart_service(const char *name)
{
	switch (program_restart(name))
	{
		case loader_restart_ok:
			return 0;
		case loader_restart_not_allowed:
			printf("You're not allowed to\n");
			break;
		default:
			printf("There's no driver called %s\n", name);
			break;
	}
	return 1;
}

// List the drivers, or restart one
static int cmd_drivers(int count, char **arg)
{
	if (!find_devmgr())
	{
		return 1;
	}
	if (count == 0)
	{
		devmgr_driver_about about = { .id = 1 };
		for (; devmgr_ask_driver(&about); about.id++)
		{
			printf("%-15s %-10s %-9s %u device%s", about.file, about.classname, driver_state(about.state),
				(unsigned)about.devices, (about.devices == 1) ? "" : "s");
			if (about.restarts > 0)
			{
				printf(", restarted %u time%s", (unsigned)about.restarts, (about.restarts == 1) ? "" : "s");
			}
			printf("\n");
		}
		return 0;
	}
	if (count != 2 || strcmp(arg[0], "restart") != 0)
	{
		printf("Usage: drivers\n"
			"       drivers restart NAME\n");
		return 1;
	}
	switch (devmgr_restart(arg[1]))
	{
		case devmgr_restart_ok:
			return 0;
		case devmgr_restart_not_allowed:
			printf("You're not allowed to\n");
			break;
		default:
			return restart_service(arg[1]);
	}
	return 1;
}

// Ask about one of the machines that run BFOS on our networks. false: there isn't one, or (after it's said so)
// nothing knows
static bool get_machine(u32 which, cluster_answer *a)
{
	static cap_id cluster = { CAP_ALL };
	if (cluster.id == CAP_ALL)
	{
		cluster = auth_get_service("cluster");
	}
	cluster_ask ask = { .header = { CLUSTER_MACHINE, sizeof(ask) - sizeof(net_packet) }, .which = which };
	cap_id from = cluster;
	if (cluster.id == 0 || cluster.id == CAP_ALL || !ipc_reply(cluster, &ask, sizeof(ask), NULL, 0)
		|| ipc_recv(&from, a, sizeof(*a), NULL, 0, true) != sizeof(*a))
	{
		printf("Nothing knows\n");
		cluster.id = CAP_ALL;
		return false;
	}
	return a->ok;
}

// Run a program on another machine. It's the same as if it was here, other than that
static int cmd_on(int count, char **arg)
{
	cluster_answer a;
	char id[9];
	if (count < 2)
	{
		printf("Usage: on MACHINE PROGRAM [ARGUMENTS]\n");
		return 1;
	}
	for (u32 i = 0; get_machine(i, &a); i++)
	{
		snprintf(id, sizeof(id), "%08x", (unsigned)a.machine.id);
		if (strcmp(id, arg[0]) != 0)
		{
			continue;
		}
		if (i != 0 && a.machine.host == 0)
		{
			printf("%s can't run our programs\n", id);
			return 1;
		}
		printf("(on %s)\n", id);
		if (!run_here(a.machine.host, count - 1, arg + 1))
		{
			printf("Couldn't start %s\n", arg[1]);
			return 1;
		}
		return 0;
	}
	printf("There's no machine %s\n", arg[0]);
	return 1;
}

// List them
static int cmd_machines(int count, char **arg)
{
	static const char *const states[] = { "", "this one", "new", "here", "quiet" };
	cluster_answer a;
	(void)count;
	(void)arg;
	for (u32 i = 0; get_machine(i, &a); i++)
	{
		printf("%08x  %-8s  %-5s  ", (unsigned)a.machine.id, (a.machine.state <= cluster_quiet) ? states[a.machine.state] : "?",
			(a.machine.arch == cluster_amd64) ? "AMD64" : "x86");
		if (i != 0)
		{
			print_address(a.machine.ip);
		}
		printf("\n");
	}
	return 0;
}

// List what we've started
static int cmd_jobs(int count, char **arg)
{
	(void)count;
	(void)arg;
	pthread_mutex_lock(&jobs_lock);
	for (int idx = 0; idx < MAX_JOBS; idx++)
	{
		const struct job *j = &jobs[idx];
		if (j->process.id != 0)
		{
			printf("%-5u  %-8s  %s\n", (unsigned)j->pid, (j->machine[0] != '\0') ? j->machine : "here", j->name);
		}
	}
	pthread_mutex_unlock(&jobs_lock);
	return 0;
}

// Why couldn't it be moved ?
static void print_moved(u32 moved)
{
	static const char *const why[] = { "It couldn't be moved", "", "", "There's no machine with that id",
		"That machine doesn't have enough memory", "Something else is being moved, or it's waiting for another machine",
		"One of the machines isn't answering", "That machine's processor or kernel is different",
		"A machine that it's connected to can't talk to that one" };
	static const char *const tied[] = { "physical memory", "ports", "interrupts", "a boot module", "the network between the machines",
		"memory that it shares" };
	const u32 result = MOVE_RESULT(moved);
	if (result == MOVE_TIED)
	{
		printf("It can't be moved, as it uses");
		const char *before = " ";
		for (size_t idx = 0; idx < sizeof(tied) / sizeof(*tied); idx++)
		{
			if (MOVE_WHY(moved) & (1u << idx))
			{
				printf("%s%s", before, tied[idx]);
				before = ", ";
			}
		}
		printf("\n");
	}
	else if (result != MOVE_DONE)
	{
		printf("%s\n", why[(result < sizeof(why) / sizeof(*why)) ? result : 0]);
	}
}

// Move one to another machine, while it's running. Or this one
static int cmd_move(int count, char **arg)
{
	cluster_answer a;
	char *end;
	const bool us = (count == 2 && strcmp(arg[0], "crash") == 0);
	const u32 pid = (count == 2 && !us) ? strtoul(arg[0], &end, 10) : 0;
	const bool here = (count == 2 && strcmp(arg[1], "here") == 0);
	u32 machine = (count == 2 && !here) ? strtoul(arg[1], &end, 16) : 0;
	struct job *j = NULL;
	cap_id process = { 0 }; // (us)
	if (count != 2 || (!us && pid == 0) || (!here && (machine == 0 || *end != '\0')))
	{
		printf("Usage: move PID MACHINE, or move crash MACHINE (or \"here\": see jobs, and machines)\n");
		return 1;
	}
	if (here)
	{
		if (!get_machine(0, &a))
		{
			return 1;
		}
		machine = a.machine.id;
	}
	pthread_mutex_lock(&jobs_lock);
	for (int idx = 0; idx < MAX_JOBS; idx++)
	{
		if (!us && jobs[idx].process.id != 0 && jobs[idx].pid == pid)
		{
			j = &jobs[idx];
			process = j->process;
		}
	}
	pthread_mutex_unlock(&jobs_lock);
	if (!us && j == NULL)
	{
		printf("There's no job %u\n", (unsigned)pid);
		return 1;
	}
	const u32 moved = process_move(process, machine);
	if (MOVE_RESULT(moved) != MOVE_DONE)
	{
		print_moved(moved);
		return 1;
	}
	pthread_mutex_lock(&jobs_lock);
	if (j != NULL && j->process.id == process.id)
	{
		snprintf(j->machine, sizeof(j->machine), "%s", here ? "" : arg[1]);
	}
	pthread_mutex_unlock(&jobs_lock);
	printf("Moved\n");
	return 0;
}

static void print_packet(const char *data, int length, u32 ip, u16 port)
{
	print_address(ip);
	printf(":%u said: ", port);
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
		printf(got == -2 ? "Nobody has that port\n" : "No answer\n");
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

// Say what went wrong with a socket, and close it. Returns 1
static int socket_failed(const char *what, int fd)
{
	printf("%s: %s\n", what, strerror(errno));
	if (fd >= 0)
	{
		close(fd);
	}
	return 1;
}

static bool send_all(int fd, const char *data, size_t length)
{
	while (length > 0)
	{
		ssize_t sent = send(fd, data, length, 0);
		if (sent <= 0)
		{
			return false;
		}
		data += sent;
		length -= sent;
	}
	return true;
}

static int cmd_lookup(int count, char **arg)
{
	struct addrinfo *found, *a;
	int error;
	if (count != 1)
	{
		printf("Usage: lookup NAME\n");
		return 1;
	}
	error = getaddrinfo(arg[0], "0", NULL, &found);
	if (error != 0)
	{
		printf("%s: %s\n", arg[0], gai_strerror(error));
		return 1;
	}
	for (a = found; a != NULL; a = a->ai_next)
	{
		printf("%s\n", inet_ntoa(((struct sockaddr_in *)a->ai_addr)->sin_addr));
	}
	freeaddrinfo(found);
	return 0;
}

// Connect to HOST or HOST:PORT. Returns the socket, or -1 (when it's said why)
static int connect_to_host(char *host)
{
	const struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM };
	struct addrinfo *found, *a;
	char *port = strchr(host, ':');
	int fd = -1, error;
	if (port != NULL)
	{
		*port++ = '\0';
	}
	error = getaddrinfo(host, (port != NULL) ? port : "http", &hints, &found);
	if (error != 0)
	{
		printf("%s: %s\n", host, gai_strerror(error));
		return -1;
	}
	for (a = found; a != NULL && fd < 0; a = a->ai_next)
	{
		fd = socket(AF_INET, SOCK_STREAM, 0);
		if (fd >= 0 && connect(fd, a->ai_addr, a->ai_addrlen) != 0)
		{
			socket_failed(host, fd);
			fd = -1;
		}
	}
	freeaddrinfo(found);
	return fd;
}

// Get a web page (with HTTP 1.0, so that the end of the connection's the end of it)
static int cmd_fetch(int count, char **arg)
{
	static char data[8192];
	char host[256], *url = (count >= 1) ? arg[0] : NULL;
	const char *path;
	FILE *to = stdout;
	size_t have = 0, total = 0;
	ssize_t got;
	char *body = NULL;
	int fd;
	if (count < 1 || count > 2)
	{
		printf("Usage: fetch HOST[:PORT]/PATH [FILE]\n");
		return 1;
	}
	if (strncmp(url, "http://", 7) == 0)
	{
		url += 7;
	}
	path = strchr(url, '/');
	if ((path != NULL ? (size_t)(path - url) : strlen(url)) >= sizeof(host))
	{
		printf("That name's too long\n");
		return 1;
	}
	snprintf(host, sizeof(host), "%.*s", (int)(path != NULL ? (size_t)(path - url) : strlen(url)), url);
	int length = snprintf(data, sizeof(data), "GET %s HTTP/1.0\r\nHost: %s\r\n\r\n", path != NULL ? path : "/", host);
	if (length >= (int)sizeof(data))
	{
		printf("That's too long\n");
		return 1;
	}
	fd = connect_to_host(host);
	if (fd < 0)
	{
		return 1;
	}
	if (!send_all(fd, data, length))
	{
		return socket_failed("Couldn't ask for it", fd);
	}
	// What it says about it comes first, and then an empty line
	while (body == NULL && have < sizeof(data) - 1 && (got = recv(fd, data + have, sizeof(data) - 1 - have, 0)) > 0)
	{
		have += got;
		data[have] = '\0';
		body = strstr(data, "\r\n\r\n");
	}
	if (body == NULL)
	{
		printf("That's not a web server\n");
		close(fd);
		return 1;
	}
	body += 4;
	if (strncmp(data, "HTTP/1.", 7) != 0 || strncmp(data + 8, " 200", 4) != 0)
	{
		printf("It said: %.*s\n", (int)strcspn(data, "\r"), data);
		close(fd);
		return 1;
	}
	if (count == 2 && (to = fopen(arg[1], "w")) == NULL)
	{
		return socket_failed(arg[1], fd);
	}
	got = data + have - body;
	memmove(data, body, got);
	do
	{
		if (fwrite(data, 1, got, to) != (size_t)got)
		{
			printf("Couldn't write it: %s\n", strerror(errno));
			break;
		}
		total += got;
		got = recv(fd, data, sizeof(data), 0);
	} while (got > 0);
	if (got < 0)
	{
		printf("It stopped: %s\n", strerror(errno));
	}
	if (to != stdout)
	{
		if (fclose(to) != 0)
		{
			printf("Couldn't write it: %s\n", strerror(errno));
		}
		printf("Got %u bytes\n", (unsigned int)total);
	}
	close(fd);
	return got != 0;
}

// Be a web server, for one page and one person
static int cmd_serve(int count, char **arg)
{
	static char data[8192];
	const unsigned long port = (count == 2) ? strtoul(arg[0], NULL, 10) : 0;
	const struct timeval patience = { .tv_sec = 60 };
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port) };
	socklen_t length = sizeof(a);
	size_t have = 0, total = 0;
	ssize_t got;
	FILE *from;
	int listener, fd;
	if (port == 0 || port > 0xFFFF)
	{
		printf("Usage: serve PORT FILE\n");
		return 1;
	}
	from = fopen(arg[1], "r");
	if (from == NULL)
	{
		printf("%s: %s\n", arg[1], strerror(errno));
		return 1;
	}
	listener = socket(AF_INET, SOCK_STREAM, 0);
	if (listener < 0 || bind(listener, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(listener, 1) != 0)
	{
		fclose(from);
		return socket_failed("Couldn't have that port", listener);
	}
	setsockopt(listener, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
	fd = accept(listener, (struct sockaddr *)&a, &length);
	if (fd < 0)
	{
		fclose(from);
		return socket_failed("Nobody came", listener);
	}
	close(listener);
	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
	data[0] = '\0';
	while (strstr(data, "\r\n\r\n") == NULL && have < sizeof(data) - 1 && (got = recv(fd, data + have, sizeof(data) - 1 - have, 0)) > 0)
	{
		have += got;
		data[have] = '\0';
	}
	strcpy(data, "HTTP/1.0 200 OK\r\n\r\n");
	have = strlen(data);
	do
	{
		if (!send_all(fd, data, have))
		{
			fclose(from);
			return socket_failed("They stopped", fd);
		}
		total += have;
	} while ((have = fread(data, 1, sizeof(data), from)) > 0);
	printf("Sent %u bytes to %s\n", (unsigned int)(total - strlen("HTTP/1.0 200 OK\r\n\r\n")), inet_ntoa(a.sin_addr));
	fclose(from);
	close(fd);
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
	setenv("PATH", PATH, 0); // (what it starts have it too)
	register_command("killme", "Exits crash", cmd_killme);
	register_command("dragon88", "Try it.", cmd_dragon88);
	register_command("echo", "Echos any arguments", cmd_echo);
	register_command("list", "Echos any arguments, with a newline after each", cmd_list);
	register_command("time", "Prints the current time", cmd_time);
	register_command("help", "Prints this help message", cmd_help);
	register_command("read", "Prints a file", cmd_read);
	register_command("share", "Says who can use a file, or lets another user: share FILE [USER read|write|no]", cmd_share);
	register_command("lock", "Locks your screens, now or when they haven't been used for a while: lock [after MINUTES | never]", cmd_lock);
	register_command("ls", "Lists what's in a directory: ls [PATH]", cmd_ls);
	register_command("cd", "Changes which directory names are from: cd [PATH]", cmd_cd);
	register_command("mounts", "Lists the file systems", cmd_mounts);
	register_command("drivers", "Lists the drivers, or restarts one: drivers restart NAME", cmd_drivers);
	register_command("sync", "Waits until files that have been written are safe", cmd_sync);
	register_command("copy", "Copies a file: copy FROM TO", cmd_copy);
	register_command("write", "Makes a file with a line of text: write FILE \"TEXT\"", cmd_write);
	register_command("append", "Adds a line of text to a file", cmd_append);
	register_command("delete", "Deletes files", cmd_delete);
	register_command("rename", "Renames or moves a file or directory: rename FROM TO", cmd_rename);
	register_command("link", "Makes a symbolic link: link TO NAME", cmd_link);
	register_command("mkdir", "Makes directories", cmd_mkdir);
	register_command("rmdir", "Deletes empty directories", cmd_rmdir);
	register_command("run", "Starts a program, and doesn't wait: run PROGRAM [ARGUMENTS]", cmd_run);
	register_command("new", "Runs a program in a new terminal: new PROGRAM [ARGUMENTS]", cmd_new);
	register_command("jobs", "Lists what run and new have started, and which machine it's on", cmd_jobs);
	register_command("move", "Moves a program to another machine while it's running: move PID MACHINE", cmd_move);
	register_command("machines", "Lists the machines that run BFOS on our networks", cmd_machines);
	register_command("on", "Runs a program on another machine: on MACHINE PROGRAM [ARGUMENTS]", cmd_on);
	register_command("network", "Lists the network cards and their addresses, or sets one: network 1 address IP/BITS [GATEWAY [DNS]]", cmd_network);
	register_command("send", "Sends text with UDP: send ADDRESS PORT TEXT", cmd_send);
	register_command("listen", "Waits for a UDP packet, and answers it: listen PORT", cmd_listen);
	register_command("lookup", "Finds a name's addresses: lookup NAME", cmd_lookup);
	register_command("fetch", "Gets a web page: fetch HOST[:PORT]/PATH [FILE]", cmd_fetch);
	register_command("serve", "Gives a file to the next web browser that asks: serve PORT FILE", cmd_serve);
	register_command("crash", "Crashes", cmd_crash);
}
