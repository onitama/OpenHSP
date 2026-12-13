// Hardware substitute using the actual installed libgpiod headers.
// Re-requesting a held line fails, so direction changes must release it.
#include <gpiod.h>
#include <assert.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>

struct gpiod_chip {};
static gpiod_chip chip;
static bool held;
static int direction = GPIOD_LINE_DIRECTION_OUTPUT;

extern "C" gpiod_chip *gpiod_chip_open(const char *path)
{
	assert(!strcmp(path, "/dev/gpio-test"));
	return &chip;
}
extern "C" void gpiod_chip_close(gpiod_chip *)
{
	assert(!held || getenv("GPIO_TEST_FAIL_LOOKUP"));
	held = false;
}

#if HSP_GPIOD_API == 1
struct gpiod_line {};
static gpiod_line line;
extern "C" gpiod_line *gpiod_chip_get_line(gpiod_chip *, unsigned int offset)
{
	assert(offset == 5);
	if (getenv("GPIO_TEST_FAIL_LOOKUP")) { errno = ENODEV; return NULL; }
	return &line;
}
extern "C" void gpiod_line_release(gpiod_line *p) { assert(p && held); held = false; }
extern "C" int gpiod_line_request_output(gpiod_line *, const char *, int)
{
	if (held) { errno = EBUSY; return -1; }
	held = true; direction = GPIOD_LINE_DIRECTION_OUTPUT; return 0;
}
extern "C" int gpiod_line_request_input(gpiod_line *, const char *)
{
	if (held) { errno = EBUSY; return -1; }
	held = true; direction = GPIOD_LINE_DIRECTION_INPUT; return 0;
}
extern "C" int gpiod_line_set_value(gpiod_line *, int) { assert(held); return 0; }
extern "C" int gpiod_line_get_value(gpiod_line *) { assert(held); return 1; }
extern "C" int gpiod_line_direction(gpiod_line *) { return direction; }
#else
struct gpiod_line_settings { gpiod_line_direction direction; };
struct gpiod_line_config { gpiod_line_direction direction; };
struct gpiod_request_config {};
struct gpiod_line_request {};
struct gpiod_line_info {};
static gpiod_line_request request;

extern "C" gpiod_line_settings *gpiod_line_settings_new(void) { return new gpiod_line_settings; }
extern "C" void gpiod_line_settings_free(gpiod_line_settings *p) { delete p; errno = EBADF; }
extern "C" int gpiod_line_settings_set_direction(gpiod_line_settings *p, gpiod_line_direction d)
{ p->direction = d; return 0; }
extern "C" int gpiod_line_settings_set_output_value(gpiod_line_settings *, gpiod_line_value) { return 0; }
extern "C" gpiod_line_config *gpiod_line_config_new(void) { return new gpiod_line_config; }
extern "C" void gpiod_line_config_free(gpiod_line_config *p) { delete p; errno = EBADF; }
extern "C" int gpiod_line_config_add_line_settings(gpiod_line_config *p, const unsigned int *offset,
		size_t count, gpiod_line_settings *settings)
{ assert(count == 1 && *offset == 5); p->direction = settings->direction; return 0; }
extern "C" gpiod_request_config *gpiod_request_config_new(void) { return new gpiod_request_config; }
extern "C" void gpiod_request_config_free(gpiod_request_config *p) { delete p; errno = EBADF; }
extern "C" void gpiod_request_config_set_consumer(gpiod_request_config *, const char *) {}
extern "C" gpiod_line_request *gpiod_chip_request_lines(gpiod_chip *, gpiod_request_config *, gpiod_line_config *p)
{
	if (getenv("GPIO_TEST_FAIL_REQUEST")) { errno = EACCES; return NULL; }
	if (held) { errno = EBUSY; return NULL; }
	held = true; direction = p->direction; return &request;
}
extern "C" void gpiod_line_request_release(gpiod_line_request *) { assert(held); held = false; }
extern "C" int gpiod_line_request_set_value(gpiod_line_request *, unsigned int, gpiod_line_value)
{ assert(held); return 0; }
extern "C" gpiod_line_value gpiod_line_request_get_value(gpiod_line_request *, unsigned int)
{ assert(held); return GPIOD_LINE_VALUE_ACTIVE; }
extern "C" gpiod_line_info *gpiod_chip_get_line_info(gpiod_chip *, unsigned int) { return new gpiod_line_info; }
extern "C" void gpiod_line_info_free(gpiod_line_info *p) { delete p; }
extern "C" gpiod_line_direction gpiod_line_info_get_direction(gpiod_line_info *)
{ return (gpiod_line_direction)direction; }
#endif
