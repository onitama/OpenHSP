#include "devctrl_gpio_provider.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef INCOMPLETE
static int direction = HSP_GPIO_OUTPUT;
#endif
static void log(const char *message)
{
	FILE *file = fopen(getenv("GPIO_TEST_LOG"), "a");
	if (file) { fputs(message, file); fclose(file); }
}

extern "C" int hsp3_gpio_init(void)
{
	log("init\n");
#ifdef FAIL_INIT
	errno = EACCES;
	return -1;
#else
	return 0;
#endif
}

#ifndef INCOMPLETE
extern "C" void hsp3_gpio_bye(void) { log("bye\n"); }
extern "C" int hsp3_gpio_out(int port, int)
{
	if (port == 6) { errno = EACCES; return -1; }
	direction = HSP_GPIO_OUTPUT;
	return 0;
}
extern "C" int hsp3_gpio_in(int, int *value) { direction = HSP_GPIO_INPUT; *value = 1; return 0; }
extern "C" int hsp3_gpio_dir(int, int *value) { *value = direction; return 0; }
#endif
