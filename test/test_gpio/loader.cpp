#include "devctrl_gpio.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <stdlib.h>

#ifdef NULL_DLERROR
extern "C" char* __wrap_dlerror(void) { return NULL; }
#endif

int main(int argc, char **argv)
{
	assert(argc == 2);
	gpio_init();
	assert(!*gpio_error());
	int value = -1;
	if (!strcmp(argv[1], "failure")) {
		assert(gpio_out(5, 1) < 0);
		assert(*gpio_error());
		puts(gpio_error());
		std::string load_error = gpio_error();
		// Cached load failures must survive a later argument validation error.
		assert(gpio_out(-1, 1) < 0);
		assert(gpio_out(5, 1) < 0);
		assert(load_error == gpio_error());
	} else if (!strcmp(argv[1], "operation_failure")) {
		assert(gpio_out(6, 1) < 0);
		assert(strstr(gpio_error(), "Permission denied"));
		assert(gpio_out(5, 1) == 0);
		assert(!*gpio_error());
	} else if (!strcmp(argv[1], "request_failure")) {
		assert(gpio_out(5, 1) < 0);
		assert(strstr(gpio_error(), "Permission denied"));
	} else if (!strcmp(argv[1], "cleanup_lookup_failure")) {
		assert(gpio_out(5, 1) == 0);
		setenv("GPIO_TEST_FAIL_LOOKUP", "1", 1);
		gpio_bye();
		unsetenv("GPIO_TEST_FAIL_LOOKUP");
	} else if (!strcmp(argv[1], "restart")) {
		// Initializing again keeps the loaded provider and its lines.
		assert(gpio_out(5, 1) == 0);
		gpio_init();
		assert(!*gpio_error());
		assert(gpio_dir(5, &value) == 0 && value == 2);
	} else if (!strcmp(argv[1], "range")) {
		assert(gpio_out(-1, 1) < 0);
		assert(gpio_in(-1, &value) < 0);
		assert(*gpio_error());
	} else if (!strcmp(argv[1], "global_port")) {
		assert(gpio_out(529, 1) == 0);
		assert(gpio_in(529, &value) == 0 && value == 1);
		assert(gpio_dir(529, &value) == 0 && value == 1);
	} else if (!strcmp(argv[1], "provider_range")) {
		assert(gpio_out(32, 1) < 0);
		assert(gpio_in(32, &value) < 0);
		assert(gpio_dir(32, &value) < 0);
	} else if (!strcmp(argv[1], "sequence")) {
		assert(gpio_dir(5, &value) == 0 && value == 2);
		assert(gpio_out(5, 1) == 0);
		assert(gpio_dir(5, &value) == 0 && value == 2);
		assert(gpio_out(5, 0) == 0);
		assert(gpio_in(5, &value) == 0 && value == 1);
		assert(gpio_dir(5, &value) == 0 && value == 1);
		assert(gpio_out(5, 1) == 0);
		assert(!*gpio_error());
	} else {
		assert(!strcmp(argv[1], "unused"));
	}
	gpio_bye();
	// A runtime can be initialized again in the same process.
	gpio_init();
	assert(!*gpio_error());
	gpio_bye();
}
