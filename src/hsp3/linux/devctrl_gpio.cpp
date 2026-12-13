// GPIO providers are loaded only when a GPIO command is used.
#include "devctrl_gpio.h"
#include "devctrl_gpio_provider.h"

#include <dlfcn.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#ifndef HSP_GPIO_DEFAULT_PROVIDER
#define HSP_GPIO_DEFAULT_PROVIDER "gpiod"
#endif

static void *provider_handle;
static bool provider_loaded;
static std::string provider_error;
static std::string provider_load_error;
static decltype(&hsp3_gpio_bye) provider_bye;
static decltype(&hsp3_gpio_out) provider_out;
static decltype(&hsp3_gpio_in) provider_in;
static decltype(&hsp3_gpio_dir) provider_dir;

const char *gpio_error(void)
{
	return provider_error.c_str();
}

void gpio_bye(void)
{
	if (provider_handle) {
		provider_bye();
		dlclose(provider_handle);
	}
	provider_handle = NULL;
	provider_loaded = false;
	provider_load_error.clear();
	provider_bye = NULL;
	provider_out = NULL;
	provider_in = NULL;
	provider_dir = NULL;
}

void gpio_init(void)
{
	// Dish restarts (screen 0/bgscr 0) initialize again: keep a loaded
	// provider so requested output lines are not released mid-program.
	if (!provider_handle) {
		provider_loaded = false;
		provider_load_error.clear();
	}
	provider_error.clear();
}

static bool open_provider(void)
{
	const char *selection = getenv("OPENHSP_GPIO_PROVIDER");
	if (!selection || !*selection) selection = HSP_GPIO_DEFAULT_PROVIDER;
	if (strcmp(selection, "none") == 0) {
		provider_error = "GPIO is disabled (provider none)";
		return false;
	}
	std::string filename = selection;
	if (filename == "gpiod") filename = "libhsp3gpio_gpiod.so";
	if (filename == "sysfs") filename = "libhsp3gpio_sysfs.so";

	// Bundled and make-installed providers live beside the real executable.
	if (filename.find('/') == std::string::npos) {
		char path[4096];
		ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
		if (len > 0 && len < (ssize_t)sizeof(path) - 1) {
			path[len] = 0;
			char *slash = strrchr(path, '/');
			if (slash) filename = std::string(path, slash - path + 1) + filename;
		}
	}

	void *handle = dlopen(filename.c_str(), RTLD_NOW | RTLD_LOCAL);
	if (!handle) {
		const char* error = dlerror();
		provider_error = std::string("GPIO provider: ") + (error ? error : "unknown error");
		return false;
	}
	auto init = (decltype(&hsp3_gpio_init))dlsym(handle, "hsp3_gpio_init");
	auto bye = (decltype(&hsp3_gpio_bye))dlsym(handle, "hsp3_gpio_bye");
	auto out = (decltype(&hsp3_gpio_out))dlsym(handle, "hsp3_gpio_out");
	auto in = (decltype(&hsp3_gpio_in))dlsym(handle, "hsp3_gpio_in");
	auto dir = (decltype(&hsp3_gpio_dir))dlsym(handle, "hsp3_gpio_dir");
	if (!init || !bye || !out || !in || !dir) {
		provider_error = "GPIO provider has an incomplete interface: " + filename;
		dlclose(handle);
		return false;
	}
	errno = 0;
	if (init() != 0) {
		provider_error = "GPIO initialization failed: " + filename;
		if (errno) provider_error += std::string(": ") + strerror(errno);
		bye();
		dlclose(handle);
		return false;
	}
	provider_handle = handle;
	provider_bye = bye;
	provider_out = out;
	provider_in = in;
	provider_dir = dir;
	provider_error.clear();
	return true;
}

static bool load_provider(void)
{
	if (!provider_loaded) {
		provider_loaded = true;
		if (!open_provider()) provider_load_error = provider_error;
	}
	if (!provider_handle) provider_error = provider_load_error;
	return provider_handle != NULL;
}

static bool valid_port(int port)
{
	// Each provider validates its own numbering scheme and upper bound.
	if (port >= 0) return true;
	provider_error = "GPIO port must be nonnegative";
	return false;
}

static int result(int status, const char *operation)
{
	provider_error.clear();
	if (status < 0) {
		provider_error = std::string("GPIO ") + operation + " failed";
		if (errno) provider_error += std::string(": ") + strerror(errno);
	}
	return status;
}

int gpio_out(int port, int value)
{
	if (!valid_port(port) || !load_provider()) return -1;
	errno = 0;
	return result(provider_out(port, value != 0), "output");
}

int gpio_in(int port, int *value)
{
	if (!valid_port(port)) return -2;
	if (!load_provider()) return -1;
	errno = 0;
	return result(provider_in(port, value), "input");
}

int gpio_dir(int port, int *value)
{
	if (!valid_port(port) || !load_provider()) return -1;
	errno = 0;
	return result(provider_dir(port, value), "direction query");
}
