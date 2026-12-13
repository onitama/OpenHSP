#ifndef DEVCTRL_GPIO_PROVIDER_H
#define DEVCTRL_GPIO_PROVIDER_H

// Private provider ABI. Directions match the existing gpiogetdir results.
// HSP_GPIO_MAX limits gpiod chip offsets; sysfs accepts global GPIO numbers.
enum { HSP_GPIO_INPUT = 1, HSP_GPIO_OUTPUT = 2, HSP_GPIO_MAX = 32 };

extern "C" {
int hsp3_gpio_init(void);
void hsp3_gpio_bye(void);
int hsp3_gpio_out(int port, int value);
int hsp3_gpio_in(int port, int *value);
int hsp3_gpio_dir(int port, int *value);
}

#endif
