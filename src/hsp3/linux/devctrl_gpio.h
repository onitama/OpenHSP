#ifndef DEVCTRL_GPIO_H
#define DEVCTRL_GPIO_H

void gpio_init(void);
void gpio_bye(void);
int gpio_out(int port, int value);
int gpio_in(int port, int *value);
int gpio_dir(int port, int *value);
const char *gpio_error(void);

#endif
