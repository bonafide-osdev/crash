static int cmd_killme(const char *discard)
{
	(void)discard;
	done = true;
	return 0;
}
