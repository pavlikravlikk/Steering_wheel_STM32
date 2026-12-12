#ifndef MAIN_H
#define MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f3xx_hal.h"

extern UART_HandleTypeDef huart1;
extern DMA_HandleTypeDef  hdma_usart1_tx;
extern DMA_HandleTypeDef  hdma_usart1_rx;
extern TIM_HandleTypeDef  htim6;
extern IWDG_HandleTypeDef hiwdg;

void Error_Handler(void);

/* Pin definitions (STM32F3DISCOVERY) */
#define BTN_USER_Pin       GPIO_PIN_0
#define BTN_USER_GPIO_Port GPIOA

#define LED_GPIO_Port      GPIOE
#define LED_ALL_Pins       (GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 | \
                            GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15)

#ifdef __cplusplus
}
#endif

#endif /* MAIN_H */
