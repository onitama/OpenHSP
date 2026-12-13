/*--------------------------------------------------------
	Optional GPIO provider using libgpiod
  --------------------------------------------------------*/

#include "devctrl_gpio_provider.h"
#include <gpiod.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#define GPIO_MAX HSP_GPIO_MAX

static const char *gpiod_appname = "hsp3dish";

#ifndef HSP_GPIOD_API
#error HSP_GPIOD_API must be selected by makefile.gpio
#endif

static const char *gpio_chip_path( void )
{
	const char *path = getenv("OPENHSP_GPIO_CHIP");
	if ( path != NULL && path[0] != '\0' ) return path;
	return "/dev/gpiochip0";
}

#if HSP_GPIOD_API == 2

static gpiod_chip *gchip;
static int gpio_type[GPIO_MAX];
static gpiod_line_request *gpio_request[GPIO_MAX];

static void gpio_release_line( int port )
{
	if ( gpio_request[port] != NULL ) {
		gpiod_line_request_release(gpio_request[port]);
		gpio_request[port] = NULL;
	}
	gpio_type[port] = 0;
}

static gpiod_line_request *gpio_request_line( int port, gpiod_line_direction direction, int value )
{
	gpiod_request_config *req_cfg = NULL;
	gpiod_line_request *request = NULL;
	gpiod_line_settings *settings;
	gpiod_line_config *line_cfg = NULL;
	gpiod_line_value line_value;
	int error;
	unsigned int offset = (unsigned int)port;

	if ( port < 0 || port >= GPIO_MAX ) return NULL;

	settings = gpiod_line_settings_new();
	if ( settings == NULL ) return NULL;

	if ( gpiod_line_settings_set_direction(settings, direction) != 0 ) goto cleanup;
	if ( direction == GPIOD_LINE_DIRECTION_OUTPUT ) {
		line_value = value ? GPIOD_LINE_VALUE_ACTIVE : GPIOD_LINE_VALUE_INACTIVE;
		if ( gpiod_line_settings_set_output_value(settings, line_value) != 0 ) goto cleanup;
	}

	line_cfg = gpiod_line_config_new();
	if ( line_cfg == NULL ) goto cleanup;

	if ( gpiod_line_config_add_line_settings(line_cfg, &offset, 1, settings) != 0 ) goto cleanup;

	req_cfg = gpiod_request_config_new();
	if ( req_cfg == NULL ) goto cleanup;
	gpiod_request_config_set_consumer(req_cfg, gpiod_appname);

	request = gpiod_chip_request_lines(gchip, req_cfg, line_cfg);

cleanup:
	error = errno;
	if (req_cfg) gpiod_request_config_free(req_cfg);
	if (line_cfg) gpiod_line_config_free(line_cfg);
	gpiod_line_settings_free(settings);
	errno = error;

	return request;
}

extern "C" int hsp3_gpio_init( void )
{
	gchip = gpiod_chip_open(gpio_chip_path());
	if ( gchip == NULL ) return -1;

	for (int i = 0; i < GPIO_MAX; i++) {
		gpio_type[i] = 0;
		gpio_request[i] = NULL;
	}
	return 0;
}

extern "C" void hsp3_gpio_bye( void )
{
	for (int i = 0; i < GPIO_MAX; i++) {
		gpio_release_line(i);
	}
	if ( gchip != NULL ) {
		gpiod_chip_close(gchip);
		gchip = NULL;
	}
}

extern "C" int hsp3_gpio_out( int port, int value )
{
	gpiod_line_value line_value;

	if ( port < 0 || port >= GPIO_MAX ) { errno = EINVAL; return -1; }

	if ( gpio_type[port] != GPIOD_LINE_DIRECTION_OUTPUT || gpio_request[port] == NULL ) {
		gpio_release_line(port);
		gpio_request[port] = gpio_request_line(port, GPIOD_LINE_DIRECTION_OUTPUT, value);
		if ( gpio_request[port] == NULL ) return -1;
		gpio_type[port]=GPIOD_LINE_DIRECTION_OUTPUT;
		return 0;
	}

	line_value = value ? GPIOD_LINE_VALUE_ACTIVE : GPIOD_LINE_VALUE_INACTIVE;
	if ( gpiod_line_request_set_value(gpio_request[port], (unsigned int)port, line_value) != 0 ) return -1;
	return 0;
}

extern "C" int hsp3_gpio_in( int port, int *value )
{
	gpiod_line_value line_value;

	if ( port < 0 || port >= GPIO_MAX ) { errno = EINVAL; return -2; }

	if ( gpio_type[port] != GPIOD_LINE_DIRECTION_INPUT || gpio_request[port] == NULL ) {
		gpio_release_line(port);
		gpio_request[port] = gpio_request_line(port, GPIOD_LINE_DIRECTION_INPUT, 0);
		if ( gpio_request[port] == NULL ) return -3;
		gpio_type[port]=GPIOD_LINE_DIRECTION_INPUT;
	}

	line_value = gpiod_line_request_get_value(gpio_request[port], (unsigned int)port);
	if ( line_value == GPIOD_LINE_VALUE_ERROR ) return -4;
	*value = ( line_value == GPIOD_LINE_VALUE_ACTIVE ) ? 1 : 0;
	return 0;
}

extern "C" int hsp3_gpio_dir( int port, int *value )
{
	gpiod_line_info *info;

	if ( port < 0 || port >= GPIO_MAX ) { errno = EINVAL; return -1; }
	if ( gpio_type[port] != 0 ) {
		*value = gpio_type[port] == GPIOD_LINE_DIRECTION_OUTPUT ? HSP_GPIO_OUTPUT : HSP_GPIO_INPUT;
		return 0;
	}

	info = gpiod_chip_get_line_info(gchip, (unsigned int)port);
	if ( info == NULL ) return -1;
	*value = gpiod_line_info_get_direction(info) == GPIOD_LINE_DIRECTION_OUTPUT ? HSP_GPIO_OUTPUT : HSP_GPIO_INPUT;
	gpiod_line_info_free(info);
	return 0;
}

#else

static gpiod_chip *gchip;
static gpiod_line *gline;
static int gpio_type[GPIO_MAX];

static int get_gpio_line( int port )
{
	if ( port < 0 || port >= GPIO_MAX ) { errno = EINVAL; return -1; }
	gline = gpiod_chip_get_line(gchip, port);
	if ( gline == NULL ) return -1;
	return 0;
}

extern "C" int hsp3_gpio_init( void )
{
	gchip = gpiod_chip_open(gpio_chip_path());
	if ( gchip == NULL ) return -1;

	for (int i = 0; i < GPIO_MAX; i++) {
		gpio_type[i] = 0;
	}
	return 0;
}

extern "C" void hsp3_gpio_bye( void )
{
	if ( gchip != NULL ) {
		for (int port = 0; port < GPIO_MAX; port++) {
			if (gpio_type[port] != 0) {
				gpiod_line* line = gpiod_chip_get_line(gchip, port);
				if (line) gpiod_line_release(line);
				gpio_type[port] = 0;
			}
		}
		gpiod_chip_close(gchip);
		gchip = NULL;
	}
}

extern "C" int hsp3_gpio_out( int port, int value )
{
	int i = get_gpio_line(port);
	if ( i < 0 ) return -1;

	if ( gpio_type[port] != GPIOD_LINE_DIRECTION_OUTPUT ) {
		if (gpio_type[port] != 0) gpiod_line_release(gline);
		gpio_type[port] = 0;
		if (gpiod_line_request_output(gline, gpiod_appname, value != 0) != 0) {
			return -1;
		}
		gpio_type[port]=GPIOD_LINE_DIRECTION_OUTPUT;
		return 0;
	}

	i = gpiod_line_set_value( gline, value );
	if  (i < 0 ) return -1;
	return 0;
}

extern "C" int hsp3_gpio_in( int port, int *value )
{
	int i = get_gpio_line(port);
	if ( i < 0 ) return -2;

	if ( gpio_type[port] != GPIOD_LINE_DIRECTION_INPUT ) {
		if (gpio_type[port] != 0) gpiod_line_release(gline);
		gpio_type[port] = 0;
		if (gpiod_line_request_input(gline, gpiod_appname) != 0) {
			return -3;
		}
		gpio_type[port]=GPIOD_LINE_DIRECTION_INPUT;
	}

	i = gpiod_line_get_value(gline);
	if  (i < 0 ) return -4;
	*value = i;
	return 0;
}

extern "C" int hsp3_gpio_dir( int port, int *value )
{
	int i = get_gpio_line(port);
	if ( i < 0 ) return -1;

	i = gpiod_line_direction(gline);
	*value = i == GPIOD_LINE_DIRECTION_OUTPUT ? HSP_GPIO_OUTPUT : HSP_GPIO_INPUT;
	return 0;
}

#endif
