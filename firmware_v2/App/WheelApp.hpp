#ifndef WHEEL_APP_HPP
#define WHEEL_APP_HPP

#ifdef __cplusplus
extern "C" {
#endif

void App_Init(void);
void App_Loop(void);
void App_OnFfbTick(void);

#ifdef __cplusplus
}
#endif

#endif /* WHEEL_APP_HPP */
