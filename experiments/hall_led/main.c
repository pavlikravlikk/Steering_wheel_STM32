/*
 * hall_led: 3 x SS49E Hall sensors -> ADC -> 3 LEDs, each LED follows its own sensor.
 * Board: STM32F3Discovery (STM32F303VC). Bare registers, no HAL, no CubeMX.
 *
 *   sensor 1 OUT -> PA3 (ADC1_IN4)    LED 1 -> PD12 (TIM4_CH1)
 *   sensor 2 OUT -> PA2 (ADC1_IN3)    LED 2 -> PD13 (TIM4_CH2)
 *   sensor 3 OUT -> PC1 (ADC1_IN7)    LED 3 -> PD14 (TIM4_CH3)
 *   each LED: pin -> 150..220 ohm -> LED anode, cathode -> GND. PWM 1 kHz.
 *
 * At power-up (NO magnets near!) each sensor's own resting voltage is measured
 * and used as its zero, because the sensors differ (e.g. 1570 vs 1770 mV).
 * Clock: default HSI 8 MHz.
 */
#include "stm32f3xx.h"

#define N         3
#define VDDA_MV   3000u   /* ADC reference = board 3V rail                    */
#define DEADBAND  30u     /* mV above zero that still counts as "no magnet"   */
#define SPAN      700u    /* mV above zero for full brightness (1500->2200)   */
#define PWM_TOP   1000u   /* PWM steps (ARR + 1)                               */

static const uint32_t channel[N] = { 4, 3, 7 };    /* PA3, PA2, PC1 */

/* Live values: read them with ./live.sh */
volatile uint32_t g_zero[N]; /* resting voltage of each sensor, mV */
volatile uint32_t g_mv[N];   /* current voltage, mV                */
volatile uint32_t g_duty[N]; /* LED duty, 0..PWM_TOP               */

void SystemInit(void) { /* startup file calls this; HSI 8 MHz default is fine */ }

static void delay(volatile uint32_t n) { while (n--) { } }

static void adc_init(void)
{
    RCC->AHBENR |= RCC_AHBENR_GPIOAEN | RCC_AHBENR_GPIOCEN | RCC_AHBENR_ADC12EN;
    GPIOA->MODER |= (3u << (3 * 2)) | (3u << (2 * 2));   /* PA3, PA2 = analog */
    GPIOC->MODER |= 3u << (1 * 2);                       /* PC1 = analog */

    ADC12_COMMON->CCR |= ADC_CCR_CKMODE_0;          /* ADC clock = HCLK/1 */

    ADC1->CR = 0;                                   /* regulator: 10 -> 00 */
    ADC1->CR = ADC_CR_ADVREGEN_0;                   /* regulator: 00 -> 01 */
    delay(1000);                                    /* >10 us */

    ADC1->CR |= ADC_CR_ADCAL;                       /* self-calibration */
    while (ADC1->CR & ADC_CR_ADCAL) { }
    delay(100);

    ADC1->SMPR1 = (7u << ADC_SMPR1_SMP3_Pos) | (7u << ADC_SMPR1_SMP4_Pos)
                | (7u << ADC_SMPR1_SMP7_Pos);       /* longest sample time */

    ADC1->CR |= ADC_CR_ADEN;
    while (!(ADC1->ISR & ADC_ISR_ADRDY)) { }
}

/* One sensor, averaged over 16 conversions, in mV. */
static uint32_t read_mv(int i)
{
    ADC1->SQR1 = channel[i] << ADC_SQR1_SQ1_Pos;
    uint32_t sum = 0;
    for (int k = 0; k < 16; k++) {
        ADC1->CR |= ADC_CR_ADSTART;
        while (!(ADC1->ISR & ADC_ISR_EOC)) { }
        sum += ADC1->DR;                            /* reading DR clears EOC */
    }
    return (sum / 16) * VDDA_MV / 4095;
}

static void pwm_init(void)
{
    RCC->AHBENR  |= RCC_AHBENR_GPIODEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM4EN;

    for (int pin = 12; pin <= 14; pin++) {          /* PD12..PD14 = AF2 (TIM4_CH1..3) */
        GPIOD->MODER  = (GPIOD->MODER & ~(3u << (pin * 2))) | (2u << (pin * 2));
        GPIOD->AFR[1] = (GPIOD->AFR[1] & ~(0xFu << ((pin - 8) * 4))) | (2u << ((pin - 8) * 4));
    }

    TIM4->PSC   = 8 - 1;                            /* 8 MHz / 8 = 1 MHz */
    TIM4->ARR   = PWM_TOP - 1;                      /* 1 MHz / 1000 = 1 kHz */
    TIM4->CCMR1 = (6u << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE    /* CH1 PWM mode 1 */
                | (6u << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;   /* CH2 */
    TIM4->CCMR2 = (6u << TIM_CCMR2_OC3M_Pos) | TIM_CCMR2_OC3PE;   /* CH3 */
    TIM4->CCER  = TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC3E;
    TIM4->EGR   = TIM_EGR_UG;
    TIM4->CR1   = TIM_CR1_CEN;
}

static void set_led(int i, uint32_t duty)
{
    if (i == 0) TIM4->CCR1 = duty;
    if (i == 1) TIM4->CCR2 = duty;
    if (i == 2) TIM4->CCR3 = duty;
}

int main(void)
{
    adc_init();
    pwm_init();

    delay(200000);                                  /* let the sensors settle */
    for (int i = 0; i < N; i++) g_zero[i] = read_mv(i);

    for (;;) {
        for (int i = 0; i < N; i++) {
            uint32_t mv   = read_mv(i);
            uint32_t from = g_zero[i] + DEADBAND;

            uint32_t lin;                           /* 0..PWM_TOP */
            if (mv <= from)             lin = 0;
            else if (mv >= from + SPAN) lin = PWM_TOP;
            else                        lin = (mv - from) * PWM_TOP / SPAN;

            uint32_t duty = lin * lin / PWM_TOP;    /* squared: eye sees it more evenly */
            set_led(i, duty);
            g_mv[i] = mv; g_duty[i] = duty;
        }
        delay(8000);
    }
}
