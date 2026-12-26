#pragma once
typedef int gpio_num_t;extern int viteOn;extern bool viteTenu;inline void gpio_hold_en(gpio_num_t p){if(p==21)viteTenu=viteOn;}inline void gpio_hold_dis(gpio_num_t p){if(p==21)viteTenu=false;}inline void gpio_deep_sleep_hold_en(){}
