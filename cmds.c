static int cmd_killme(const char *discard)
{
	(void)discard;
	done = true;
	return 0;
}

static int cmd_dragon88(const char *discard)
{
	(void)discard;
	printf("THE MAKER!!\n");
	return 0;
}

static int cmd_echo(const char *msg)
{
	printf("%s", msg);
	return 0;
}
