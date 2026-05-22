/* =============================================================
   Smart Door Lock System — STM32F446RE + FreeRTOS
   Course  : RTOS Development (24ECE4204)
   Board   : NUCLEO-F446RE
   RTOS    : FreeRTOS (CMSIS V2)

   PIN MAP:
     PA5  -> GREEN  LED  (Access Granted)
     PC0  -> RED    LED  (Access Denied)
     PC1  -> YELLOW LED  (System Ready)
     PC2  -> BUZZER      (Alert)
     PC3  -> BUTTON_1    (Correct Password - Active LOW)
     PC4  -> BUTTON_2    (Wrong Attempt   - Active LOW)
     PA2  -> USART2 TX   (Serial Monitor  115200 baud)
   ============================================================= */

#include "main.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"
#include "event_groups.h"
#include "semphr.h"
#include "timers.h"
#include <stdio.h>
#include <string.h>

/* ============================================================= */
/*  PERIPHERAL HANDLES                                           */
/* ============================================================= */
UART_HandleTypeDef huart2;

/* ============================================================= */
/*  FREERTOS HANDLES                                             */
/* ============================================================= */
osThreadId_t       SecurityTaskHandle;
osThreadId_t       DoorControlTaskHandle;
osThreadId_t       DisplayTaskHandle;
osTimerId_t        AutoLockTimerHandle;
osMutexId_t        DoorMutexHandle;
osEventFlagsId_t   DoorEventFlagsHandle;

/* ============================================================= */
/*  TASK ATTRIBUTES                                              */
/* ============================================================= */
const osThreadAttr_t SecurityTask_attributes = {
    .name       = "SecurityTask",
    .stack_size = 256 * 4,
    .priority   = (osPriority_t) osPriorityHigh,
};

const osThreadAttr_t DoorControlTask_attributes = {
    .name       = "DoorControlTask",
    .stack_size = 256 * 4,
    .priority   = (osPriority_t) osPriorityNormal,
};

const osThreadAttr_t DisplayTask_attributes = {
    .name       = "DisplayTask",
    .stack_size = 256 * 4,
    .priority   = (osPriority_t) osPriorityLow,
};

const osTimerAttr_t AutoLockTimer_attributes = {
    .name = "AutoLockTimer"
};

const osMutexAttr_t DoorMutex_attributes = {
    .name = "DoorMutex"
};

const osEventFlagsAttr_t DoorEventFlags_attributes = {
    .name = "DoorEventFlags"
};

/* ============================================================= */
/*  EVENT FLAG BITS                                              */
/* ============================================================= */
#define EVENT_CORRECT_PASSWORD   (1UL << 0)
#define EVENT_WRONG_ATTEMPT      (1UL << 1)
#define EVENT_AUTO_LOCK          (1UL << 2)

/* ============================================================= */
/*  DOOR STATE                                                   */
/* ============================================================= */
typedef enum { DOOR_LOCKED, DOOR_UNLOCKED } DoorState_t;
static volatile DoorState_t doorState     = DOOR_LOCKED;
static volatile uint8_t     wrongAttempts = 0;

/* ============================================================= */
/*  FUNCTION PROTOTYPES                                          */
/* ============================================================= */
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
void MX_FREERTOS_Init(void);
void SecurityTask(void *argument);
void DoorControlTask(void *argument);
void DisplayTask(void *argument);
void AutoLockTimerCallback(void *argument);
static void uart_print(const char *msg);

/* ============================================================= */
/*  MAIN                                                         */
/* ============================================================= */
int main(void)
{
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_USART2_UART_Init();

    uart_print("\r\n");
    uart_print("========================================\r\n");
    uart_print("  Smart Door Lock  |  STM32F446RE\r\n");
    uart_print("  FreeRTOS Project |  24ECE4204\r\n");
    uart_print("========================================\r\n");
    uart_print("  BUTTON_1 (PC3) = Correct Password\r\n");
    uart_print("  BUTTON_2 (PC4) = Wrong Attempt\r\n");
    uart_print("========================================\r\n\r\n");

    osKernelInitialize();
    MX_FREERTOS_Init();
    osKernelStart();

    while (1) {}
}

/* ============================================================= */
/*  FREERTOS INIT                                                */
/* ============================================================= */
void MX_FREERTOS_Init(void)
{
    DoorMutexHandle      = osMutexNew(&DoorMutex_attributes);
    DoorEventFlagsHandle = osEventFlagsNew(&DoorEventFlags_attributes);

    AutoLockTimerHandle  = osTimerNew(AutoLockTimerCallback,
                                      osTimerOnce,
                                      NULL,
                                      &AutoLockTimer_attributes);

    SecurityTaskHandle    = osThreadNew(SecurityTask,
                                        NULL,
                                        &SecurityTask_attributes);

    DoorControlTaskHandle = osThreadNew(DoorControlTask,
                                        NULL,
                                        &DoorControlTask_attributes);

    DisplayTaskHandle     = osThreadNew(DisplayTask,
                                        NULL,
                                        &DisplayTask_attributes);
}

/* ============================================================= */
/*  TIMER CALLBACK - Auto Lock after 5 seconds                  */
/* ============================================================= */
void AutoLockTimerCallback(void *argument)
{
    osEventFlagsSet(DoorEventFlagsHandle, EVENT_AUTO_LOCK);
}

/* ============================================================= */
/*  TASK 1 - Security Task (HIGH PRIORITY)                      */
/*  Reads buttons, debounces, fires event flags                  */
/* ============================================================= */
void SecurityTask(void *argument)
{
    uart_print("[RTOS] SecurityTask    STARTED  Priority: HIGH\r\n");

    for (;;)
    {
        /* BUTTON_1 - Correct Password (Active LOW) */
        if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_3) == GPIO_PIN_RESET)
        {
            osDelay(50);
            if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_3) == GPIO_PIN_RESET)
            {
                osEventFlagsSet(DoorEventFlagsHandle,
                                EVENT_CORRECT_PASSWORD);
                uart_print("[Security] BUTTON_1 pressed - Correct Password\r\n");
                while (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_3)
                       == GPIO_PIN_RESET)
                    osDelay(10);
            }
        }

        /* BUTTON_2 - Wrong Attempt (Active LOW) */
        if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_4) == GPIO_PIN_RESET)
        {
            osDelay(50);
            if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_4) == GPIO_PIN_RESET)
            {
                osEventFlagsSet(DoorEventFlagsHandle,
                                EVENT_WRONG_ATTEMPT);
                uart_print("[Security] BUTTON_2 pressed - Wrong Attempt\r\n");
                while (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_4)
                       == GPIO_PIN_RESET)
                    osDelay(10);
            }
        }

        osDelay(100);
    }
}

/* ============================================================= */
/*  TASK 2 - Door Control Task (NORMAL PRIORITY)                */
/*  Reacts to events, controls LEDs, Buzzer, Timer              */
/* ============================================================= */
void DoorControlTask(void *argument)
{
    uart_print("[RTOS] DoorControlTask STARTED  Priority: NORMAL\r\n");

    /* System Ready - Yellow LED ON */
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, GPIO_PIN_SET);
    uart_print("[Door] System READY - Door LOCKED\r\n\r\n");

    for (;;)
    {
        uint32_t flags = osEventFlagsWait(
                            DoorEventFlagsHandle,
                            EVENT_CORRECT_PASSWORD |
                            EVENT_WRONG_ATTEMPT    |
                            EVENT_AUTO_LOCK,
                            osFlagsWaitAny,
                            osWaitForever);

        /* -- CORRECT PASSWORD -- */
        if (flags & EVENT_CORRECT_PASSWORD)
        {
            osMutexAcquire(DoorMutexHandle, osWaitForever);

            doorState     = DOOR_UNLOCKED;
            wrongAttempts = 0;

            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_SET);
            HAL_GPIO_WritePin(GPIOC, GPIO_PIN_0, GPIO_PIN_RESET);
            HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, GPIO_PIN_RESET);
            HAL_GPIO_WritePin(GPIOC, GPIO_PIN_2, GPIO_PIN_RESET);

            uart_print("[Door] ACCESS GRANTED - Door UNLOCKED\r\n");
            uart_print("[Door] Auto-lock in 5 seconds...\r\n");

            osTimerStart(AutoLockTimerHandle, 5000);

            osMutexRelease(DoorMutexHandle);
        }

        /* -- WRONG ATTEMPT -- */
        if (flags & EVENT_WRONG_ATTEMPT)
        {
            osMutexAcquire(DoorMutexHandle, osWaitForever);

            wrongAttempts++;

            char buf[60];
            snprintf(buf, sizeof(buf),
                     "[Door] ACCESS DENIED - Attempt %d of 3\r\n",
                     wrongAttempts);
            uart_print(buf);

            HAL_GPIO_WritePin(GPIOC, GPIO_PIN_0, GPIO_PIN_SET);
            HAL_GPIO_WritePin(GPIOC, GPIO_PIN_2, GPIO_PIN_SET);
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET);
            HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, GPIO_PIN_RESET);

            osDelay(1000);

            HAL_GPIO_WritePin(GPIOC, GPIO_PIN_0, GPIO_PIN_RESET);
            HAL_GPIO_WritePin(GPIOC, GPIO_PIN_2, GPIO_PIN_RESET);

            /* LOCKDOWN after 3 wrong attempts */
            if (wrongAttempts >= 3)
            {
                uart_print("[Door] LOCKDOWN - 3 wrong attempts!\r\n");

                for (int i = 0; i < 8; i++)
                {
                    HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_0);
                    HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_2);
                    osDelay(250);
                }

                HAL_GPIO_WritePin(GPIOC, GPIO_PIN_0, GPIO_PIN_RESET);
                HAL_GPIO_WritePin(GPIOC, GPIO_PIN_2, GPIO_PIN_RESET);
                HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, GPIO_PIN_SET);

                wrongAttempts = 0;
                uart_print("[Door] System reset - Try again\r\n\r\n");
            }

            osMutexRelease(DoorMutexHandle);
        }

        /* -- AUTO LOCK -- */
        if (flags & EVENT_AUTO_LOCK)
        {
            osMutexAcquire(DoorMutexHandle, osWaitForever);

            doorState = DOOR_LOCKED;

            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET);
            HAL_GPIO_WritePin(GPIOC, GPIO_PIN_1, GPIO_PIN_SET);

            uart_print("[Door] AUTO-LOCKED - 5 seconds elapsed\r\n\r\n");

            osMutexRelease(DoorMutexHandle);
        }
    }
}

/* ============================================================= */
/*  TASK 3 - Display Task (LOW PRIORITY)                        */
/*  Prints status every 3 seconds                               */
/* ============================================================= */
void DisplayTask(void *argument)
{
    uart_print("[RTOS] DisplayTask     STARTED  Priority: LOW\r\n");
    uart_print("----------------------------------------\r\n");

    char buf[100];

    for (;;)
    {
        const char *stateStr = (doorState == DOOR_UNLOCKED)
                               ? "UNLOCKED" : "LOCKED  ";

        snprintf(buf, sizeof(buf),
                 "[Status] Door:%-8s | Wrong:%d/3 | Heap:%lu B\r\n",
                 stateStr,
                 wrongAttempts,
                 (unsigned long)xPortGetFreeHeapSize());

        uart_print(buf);
        osDelay(3000);
    }
}

/* ============================================================= */
/*  UART PRINT HELPER                                           */
/* ============================================================= */
static void uart_print(const char *msg)
{
    HAL_UART_Transmit(&huart2,
                      (uint8_t *)msg,
                      (uint16_t)strlen(msg),
                      HAL_MAX_DELAY);
}

/* ============================================================= */
/*  SYSTEM CLOCK - 180 MHz                                      */
/* ============================================================= */
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    RCC_OscInitStruct.HSEState       = RCC_HSE_BYPASS;
    RCC_OscInitStruct.PLL.PLLState   = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
    RCC_OscInitStruct.PLL.PLLM       = 8;
    RCC_OscInitStruct.PLL.PLLN       = 180;
    RCC_OscInitStruct.PLL.PLLP       = RCC_PLLP_DIV2;
    RCC_OscInitStruct.PLL.PLLQ       = 4;
    HAL_RCC_OscConfig(&RCC_OscInitStruct);

    HAL_PWREx_EnableOverDrive();

    RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_HCLK  |
                                       RCC_CLOCKTYPE_SYSCLK |
                                       RCC_CLOCKTYPE_PCLK1  |
                                       RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;
    HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5);
}

/* ============================================================= */
/*  GPIO INIT                                                    */
/* ============================================================= */
static void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOC,
                      GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2,
                      GPIO_PIN_RESET);

    /* PA5 - GREEN LED Output */
    GPIO_InitStruct.Pin   = GPIO_PIN_5;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* PC0 RED, PC1 YELLOW, PC2 BUZZER - Output */
    GPIO_InitStruct.Pin   = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

    /* PC3 BUTTON_1, PC4 BUTTON_2 - Input Pull-Up */
    GPIO_InitStruct.Pin  = GPIO_PIN_3 | GPIO_PIN_4;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);
}

/* ============================================================= */
/*  USART2 INIT - 115200 baud                                   */
/* ============================================================= */
static void MX_USART2_UART_Init(void)
{
    huart2.Instance          = USART2;
    huart2.Init.BaudRate     = 115200;
    huart2.Init.WordLength   = UART_WORDLENGTH_8B;
    huart2.Init.StopBits     = UART_STOPBITS_1;
    huart2.Init.Parity       = UART_PARITY_NONE;
    huart2.Init.Mode         = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    HAL_UART_Init(&huart2);
}

/* ============================================================= */
/*  ERROR HANDLER                                                */
/* ============================================================= */
void Error_Handler(void)
{
    __disable_irq();
    while (1)
    {
        HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
        HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_0);
        HAL_Delay(200);
    }
}
