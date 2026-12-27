#ifndef HW_POWER_SLEEP_H
#define HW_POWER_SLEEP_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void hw_power_sleep_start(void);
void hw_wake_display(void);
void hw_sleep_display(void);
bool hw_is_display_sleeping(void);

#ifdef __cplusplus
}
#endif

#endif /* HW_POWER_SLEEP_H */
