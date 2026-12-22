// Legacy sysfs GPIO. Selected explicitly; never an automatic fallback.
#include "devctrl_gpio_provider.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <set>

#ifndef HSP_GPIO_SYSFS_ROOT
#define HSP_GPIO_SYSFS_ROOT "/sys/class/gpio"
#endif

static std::set<int> exported;

static int write_file(const char *path, const char *value)
{
	int fd = open(path, O_WRONLY | O_CLOEXEC);
	if (fd < 0) return -1;
	size_t length = strlen(value);
	ssize_t written;
	do { written = write(fd, value, length); } while (written < 0 && errno == EINTR);
	int error = errno;
	close(fd);
	if (written == (ssize_t)length) return 0;
	errno = written < 0 ? error : EIO;
	return -1;
}

static int write_port(const char *file, int port)
{
	char value[16];
	snprintf(value, sizeof(value), "%d", port);
	return write_file(file, value);
}

static bool valid_port(int port)
{
	if (port >= 0) return true;
	errno = EINVAL;
	return false;
}

static void port_file(char *path, size_t size, int port, const char *name)
{
	snprintf(path, size, HSP_GPIO_SYSFS_ROOT "/gpio%d/%s", port, name);
}

static int export_port(int port)
{
	if (!valid_port(port)) return -1;
	char path[4096];
	port_file(path, sizeof(path), port, "direction");
	if (access(path, F_OK) == 0) return 0;
	if (write_port(HSP_GPIO_SYSFS_ROOT "/export", port) != 0) return -1;
	exported.insert(port);
	usleep(100000);
	return 0;
}

static int write_port_file(int port, const char *name, const char *value)
{
	char path[4096];
	port_file(path, sizeof(path), port, name);
	return write_file(path, value);
}

static int set_direction(int port, const char *direction)
{
	if (export_port(port) != 0) return -1;
	return write_port_file(port, "direction", direction);
}

static int read_port(int port, const char *name, char *buffer, size_t size)
{
	if (!valid_port(port)) return -1;
	char path[4096];
	port_file(path, sizeof(path), port, name);
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return -1;
	ssize_t count;
	do { count = read(fd, buffer, size - 1); } while (count < 0 && errno == EINTR);
	int error = errno;
	close(fd);
	if (count <= 0) { errno = count < 0 ? error : EIO; return -1; }
	buffer[count] = 0;
	return 0;
}

extern "C" int hsp3_gpio_init(void)
{
	exported.clear();
	return access(HSP_GPIO_SYSFS_ROOT "/export", F_OK);
}

extern "C" void hsp3_gpio_bye(void)
{
	for (int port : exported) write_port(HSP_GPIO_SYSFS_ROOT "/unexport", port);
	exported.clear();
}

extern "C" int hsp3_gpio_out(int port, int value)
{
	if (export_port(port) != 0) return -1;
	char buffer[16];
	// An output line only needs its value, which honours active_low.
	if (read_port(port, "direction", buffer, sizeof(buffer)) == 0 &&
	    strncmp(buffer, "out", 3) == 0) {
		return write_port_file(port, "value", value ? "1" : "0");
	}
	// high/low switch to output glitch-free but set the raw level, so
	// invert them for active-low lines to match writes to value.
	bool active_low = read_port(port, "active_low", buffer, sizeof(buffer)) == 0 &&
	                  buffer[0] == '1';
	return write_port_file(port, "direction", (value != 0) != active_low ? "high" : "low");
}

extern "C" int hsp3_gpio_in(int port, int *value)
{
	if (set_direction(port, "in") != 0) return -1;
	char buffer[16];
	if (read_port(port, "value", buffer, sizeof(buffer)) != 0) return -1;
	if (buffer[0] != '0' && buffer[0] != '1') { errno = EIO; return -1; }
	*value = buffer[0] == '1';
	return 0;
}

extern "C" int hsp3_gpio_dir(int port, int *value)
{
	char buffer[16];
	if (read_port(port, "direction", buffer, sizeof(buffer)) != 0) return -1;
	if (strncmp(buffer, "in", 2) == 0) *value = HSP_GPIO_INPUT;
	else if (strncmp(buffer, "out", 3) == 0) *value = HSP_GPIO_OUTPUT;
	else { errno = EIO; return -1; }
	return 0;
}
