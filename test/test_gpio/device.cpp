#include <stdio.h>
#include "../../src/hsp3dish/hgio.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <string.h>
#include <string>
#include <unistd.h>

void hsp3dish_setdevinfo_io(HSP3DEVINFO *info);
void hsp3dish_termdevinfo_io(void);

static const char *fixture;
static int i2c_open_error = EACCES;
static bool i2c_ioctl_error;

// Substitute a regular file for hardware. All other paths retain real file I/O.
extern "C" int __real_open(const char *path, int flags, ...);
extern "C" int __wrap_open(const char *path, int flags, ...)
{
	if (!strcmp(path, "/dev/i2c-1")) {
		if (i2c_open_error) { errno = i2c_open_error; return -1; }
		return __real_open(fixture, flags);
	}
	if (!strncmp(path, "/dev/spidev", 11)) { errno = ENOENT; return -1; }
	return __real_open(path, flags);
}

extern "C" int __wrap_ioctl(int, unsigned long request, ...)
{
	if (request == I2C_SLAVE && !i2c_ioctl_error) return 0;
	errno = EIO;
	return -1;
}

int main(int argc, char **argv)
{
	assert(argc == 2);
	fixture = argv[1];
	HSP3DEVINFO info = {};
	hsp3dish_setdevinfo_io(&info);
	auto control = [&](const char *cmd, int p1 = 0, int p2 = 0, int p3 = 0) {
		return info.devcontrol(const_cast<char *>(cmd), p1, p2, p3);
	};
	auto error = [&]() {
		char *message = info.devinfo(const_cast<char *>("error"));
		assert(message == info.error);
		return std::string(message);
	};
	assert(error().empty());
	assert(control("gpio", 6, 1) < 0);
	std::string gpio_message = error();
	assert(gpio_message.find("Permission denied") != std::string::npos);
	assert(info.devinfo(const_cast<char *>("name")));
	assert(error() == gpio_message && error() == gpio_message);

	assert(control("gpiodir", 5, 99) < 0);
	assert(error().find("gpiodir") != std::string::npos);
	assert(error().find("Invalid argument") != std::string::npos);
	assert(control("gpio", 5, 1) == 0 && error().empty());
	assert(control("gpio", 6, 1) < 0);
	assert(control("i2cread", 0) < 0);
	assert(error().find("i2cread") != std::string::npos);
	assert(error().find("GPIO") == std::string::npos);
	assert(control("spiconfigureh", 1000000) == 0 && error().empty());

	// Positive error statuses remain unchanged, but still produce diagnostics.
	assert(control("i2copen", 0x20, 0) == 1);
	assert(error().find("Permission denied") != std::string::npos);
	i2c_open_error = 0;
	i2c_ioctl_error = true;
	assert(control("i2copen", 0x20, 0) == 2);
	assert(error().find("Input/output error") != std::string::npos);
	i2c_ioctl_error = false;
	assert(control("i2copen", 0x20, 0) == 0 && error().empty());
	assert(control("gpio", 6, 1) < 0);
	assert(control("i2cread", 0) == 42 && error().empty());
	assert(control("i2cclose", 0) == 0 && error().empty());
	assert(control("i2close", 0) == 0 && error().empty());
	assert(control("spiopen", 0, 0, 0) == 1);
	assert(error().find("spiopen") != std::string::npos);
	assert(control("spisetmode", 0, 0) == 2);
	assert(error().find("spisetmode") != std::string::npos);
	assert(control("spigetmode", 0) == -2);
	assert(error().find("spigetmode") != std::string::npos);

	assert(control("gpio", 6, 1) < 0);
	std::string missing = std::string(fixture) + ".missing";
	assert(info.devprm(const_cast<char *>(missing.c_str()), const_cast<char *>("x")) < 0);
	assert(error().find("devprm") != std::string::npos);
	assert(error().find("No such file") != std::string::npos);
	assert(info.devprm(const_cast<char *>(fixture), const_cast<char *>("ok")) == 0);
	assert(error().empty());
	assert(info.devprm(const_cast<char *>("/dev/full"), const_cast<char *>("x")) < 0);
	assert(error().find("No space left") != std::string::npos);
	assert(control("unknown") == -1);
	assert(error().find("Unknown device command") != std::string::npos);
	assert(control("GPIO", 5, 1) == 0 && error().empty());
	assert(control("gpio", 6, 1) < 0);
	hsp3dish_termdevinfo_io();
	hsp3dish_setdevinfo_io(&info);
	assert(error().empty());
	hsp3dish_termdevinfo_io();
}
