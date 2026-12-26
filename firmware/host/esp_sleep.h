#pragma once
#define ESP_GPIO_WAKEUP_GPIO_HIGH 1
#define ESP_GPIO_WAKEUP_GPIO_LOW 0
inline void esp_deep_sleep_enable_gpio_wakeup(uint64_t m,int niv){if(m&1&&!niv)reveilCharge=true;}
#define ESP_SLEEP_WAKEUP_TIMER 4
inline int esp_sleep_get_wakeup_cause(){return reveilCause;}inline void esp_sleep_enable_timer_wakeup(uint64_t us){reveilMs=us/1000;}
inline void esp_deep_sleep_start(){if(railOn)fautes++;js_sleep();}
