/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "FreeRTOSConfig.h"
#include "task.h"
#include "main.h"
#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "MLX90640_I2C_Driver.h"
#include "thermal_dma.h"
#include "thermal_test.h"
#include "record_control.h"
#include "LD6002_UART.h"
#include "LD6002.h"
#include "uwb_log.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "thermal_test.h"
#include "record_control.h"
#include "mk_app.h"
#include "fc_arm_status.h"
#include "gps_raw.h"
#include "usart.h"
#include <stdio.h>
#include <string.h>
#include "led_strip.h"
#include "fatfs.h"
#include "audio_player.h"
#include "uwb_range.h"
#include "i2c.h"
#include "app_storage.h"
#include "app_log.h"
#if PMW3901_FLOW_MAVLINK
#include "pmw3901.h"
#endif
#if APP_CAMERA_ENABLED
#include "camera_snapshot.h"
#if CAMERA_FLOW_BENCH
#include "camera_flow.h"
#endif
#endif
#if BOARD_BENCH_TEST
#include "board_bench.h"
#endif
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define STATUS_LED_COUNT 80U
#define STATUS_LED_STEP 5U
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
#if APP_CAMERA_ENABLED
/* The encoder uses stack scratch heavily. Keep its stack in fast DTCM even
 * though the enlarged shared RTOS heap lives in D2 SRAM. */
static uint64_t camera_task_stack[16384 / sizeof(uint64_t)];
static StaticTask_t camera_task_control;
#endif


/* USER CODE END Variables */
/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for uart_bluetooth */
osThreadId_t uart_bluetoothHandle;
const osThreadAttr_t uart_bluetooth_attributes = {
  .name = "uart_bluetooth",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityLow,
};
/* Definitions for led_blink */
osThreadId_t led_blinkHandle;
const osThreadAttr_t led_blink_attributes = {
  .name = "led_blink",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityLow,
};
/* Definitions for mavlinkTask */
osThreadId_t mavlinkTaskHandle;
const osThreadAttr_t mavlinkTask_attributes = {
  .name = "mavlinkTask",
  .stack_size = 1024 * 4,
  .priority = (osPriority_t) osPriorityAboveNormal,
};
/* Definitions for gpsTask */
osThreadId_t gpsTaskHandle;
const osThreadAttr_t gpsTask_attributes = {
  .name = "gpsTask",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for audio1 */
osThreadId_t audio1Handle;
const osThreadAttr_t audio1_attributes = {
  .name = "audio1",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for thermalTask */
osThreadId_t thermalTaskHandle;
const osThreadAttr_t thermalTask_attributes = {
  .name = "thermalTask",
  .stack_size = 2048 * 4,
  .priority = (osPriority_t) osPriorityLow,
};

osThreadId_t LD6002TaskHandle;
extern void LD6002_Task(void *arg);
const osThreadAttr_t LD6002_attributes = {
  .name = "LD6002",
  .stack_size = 1024 * 4,
  .priority = (osPriority_t) osPriorityLow,
};
/* Definitions for i2c1Mutex */
osMutexId_t i2c1MutexHandle;
const osMutexAttr_t i2c1Mutex_attributes = {
  .name = "i2c1Mutex",
  .attr_bits = osMutexPrioInherit,
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);
void BLUETOOTH(void *argument);
void led_blink1(void *argument);
void StartMavlinkTask(void *argument);
void StartGpsTask(void *argument);
void audio(void *argument);
void StartThermalTask(void *argument);
void LD6002(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/* Hook prototypes */
void vApplicationStackOverflowHook(TaskHandle_t task, char *name);
void vApplicationMallocFailedHook(void);

/* USER CODE BEGIN 4 */
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
  (void)task;
  (void)name;
  /* No printf or allocation here: the task stack may already be damaged. */
  Error_Handler();
}
/* USER CODE END 4 */

/* USER CODE BEGIN 5 */
void vApplicationMallocFailedHook(void)
{
  Error_Handler();
}
/* USER CODE END 5 */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */
  if (!AppStorage_Init() || !AppLog_Init()) Error_Handler();
#if APP_CAMERA_ENABLED && CAMERA_FLOW_BENCH
  if (!CameraFlow_Init()) Error_Handler();
#endif
#if BOARD_CAMERA_TEST
  static const osThreadAttr_t camera_attributes = {
      .name = "camera_test", .stack_mem = camera_task_stack,
      .stack_size = sizeof(camera_task_stack),
      .cb_mem = &camera_task_control, .cb_size = sizeof(camera_task_control),
      .priority = osPriorityNormal
  };
  i2c1MutexHandle = osMutexNew(&i2c1Mutex_attributes);
  if (i2c1MutexHandle == NULL ||
      osThreadNew(CameraSnapshot_Task, NULL, &camera_attributes) == NULL)
    Error_Handler();
  return;
#endif
#if BOARD_BENCH_TEST
  static const osThreadAttr_t bench_attributes = {
      .name = "board_bench", .stack_size = 4096, .priority = osPriorityNormal
  };
  if (osThreadNew(BoardBench_Task, NULL, &bench_attributes) == NULL)
    Error_Handler();
  return;
#endif
  UWB_RangeInit();
  MAVLink_AppInit();
  GPS_RawInit();
  if (LED_Strip_Init(STATUS_LED_COUNT) != HAL_OK ||
    LED_Strip_Fill(0, 0, 0, 0) != HAL_OK ||
    LED_Strip_Show() != HAL_OK) {
    Error_Handler();
}
  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* CubeMX creates i2c1Mutex immediately after this user section. */
  /* USER CODE END RTOS_MUTEX */

  /* Create the mutex(es) */
  i2c1MutexHandle = osMutexNew(&i2c1Mutex_attributes);

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* creation of uart_bluetooth */
  uart_bluetoothHandle = osThreadNew(BLUETOOTH, NULL, &uart_bluetooth_attributes);

  /* creation of led_blink */
  led_blinkHandle = osThreadNew(led_blink1, NULL, &led_blink_attributes);

  /* creation of mavlinkTask */
  mavlinkTaskHandle = osThreadNew(StartMavlinkTask, NULL, &mavlinkTask_attributes);

  /* creation of gpsTask */
  gpsTaskHandle = osThreadNew(StartGpsTask, NULL, &gpsTask_attributes);

  /* creation of audio1 */
  audio1Handle = osThreadNew(audio, NULL, &audio1_attributes);

  /* creation of thermalTask */
  thermalTaskHandle = osThreadNew(StartThermalTask, NULL, &thermalTask_attributes);
  /* creation of LD6002Task */
  LD6002TaskHandle = osThreadNew(LD6002, NULL, &LD6002_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
static const osThreadAttr_t uwb_log_attributes = {
    .name = "uwb_log", .stack_size = 2048, .priority = osPriorityLow
};
configASSERT(osThreadNew(UWB_LogTask, NULL, &uwb_log_attributes) != NULL);
  configASSERT(RecordControl_Init());
#if APP_CAMERA_ENABLED
  static const osThreadAttr_t recorder_attributes = {
      .name="camera_record", .stack_mem=camera_task_stack,
      .stack_size=sizeof(camera_task_stack),
      .cb_mem=&camera_task_control, .cb_size=sizeof(camera_task_control),
      .priority=osPriorityLow
  };
  configASSERT(osThreadNew(CameraSnapshot_Task,NULL,&recorder_attributes)!=NULL);
#if CAMERA_FLOW_MAVLINK
  static const osThreadAttr_t flight_log_attributes = {
      .name = "flight_log", .stack_size = 3072,
      .priority = (osPriority_t)(osPriorityLow - 2)
  };
  configASSERT(osThreadNew(CameraSnapshot_FlightLogTask, NULL, &flight_log_attributes) != NULL);
#endif
#endif
#if PMW3901_FLOW_MAVLINK
  static const osThreadAttr_t pmw3901_attributes = {
      .name = "pmw3901", .stack_size = 1536, .priority = osPriorityLow
  };
  configASSERT(osThreadNew(PMW3901_Task, NULL, &pmw3901_attributes) != NULL);
#endif
  static const osThreadAttr_t uwb_attributes = {
      .name = "uwb_range", .stack_size = 4096, .priority = osPriorityLow
  };
  osThreadId_t uwb_handle = osThreadNew(UWB_RangeTask, NULL, &uwb_attributes);
  /* Optional hardware must not stop GPS/Bluetooth if allocation fails. */
  if (uwb_handle == NULL) UWB_RangeTaskUnavailable();
  (void)uwb_handle;
  /* Fail visibly rather than silently losing a task if allocation fails. */
  configASSERT(defaultTaskHandle != NULL);
  configASSERT(uart_bluetoothHandle != NULL);
  configASSERT(led_blinkHandle != NULL);
  configASSERT(mavlinkTaskHandle != NULL);
  configASSERT(gpsTaskHandle != NULL);
  configASSERT(audio1Handle != NULL);
  configASSERT(thermalTaskHandle != NULL);
  configASSERT(i2c1MutexHandle != NULL);
  configASSERT(LD6002TaskHandle != NULL);

  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  for (;;)
  {
    osDelay(1000);
  }
  /* USER CODE END StartDefaultTask */
}

/* USER CODE BEGIN Header_BLUETOOTH */
/**
* @brief Function implementing the uart_bluetooth thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_BLUETOOTH */
void BLUETOOTH(void *argument)
{
  /* USER CODE BEGIN BLUETOOTH */
    char buffer[192];
    FC_Telemetry_t fc = {0};

    for (;;)
    {
        int length;
        const char *readiness = "UNKNOWN (telemetry unavailable)";
        if (MAVLink_GetTelemetry(&fc))
        {
            uint32_t now = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
            readiness = FC_ArmReadiness(&fc, now);
            const char *arm = fc.connected
                ? (fc.armed ? "ARMED" : "DISARMED") : "UNKNOWN";
            if (fc.attitude_count == 0U)
                length = snprintf(buffer, sizeof(buffer), "Arm=%s | Attitude unavailable\r\n", arm);
            else if ((uint32_t)(now - fc.last_attitude_ms) >= 1000U)
                length = snprintf(buffer, sizeof(buffer), "Arm=%s | Attitude stale\r\n", arm);
            else
                length = snprintf(buffer, sizeof(buffer), "Yaw=%ld deg Roll=%ld deg Arm=%s\r\n",
                    (long)(fc.yaw * 57.2957795f), (long)(fc.roll * 57.2957795f), arm);
        }
        else
            length = snprintf(buffer, sizeof(buffer), "Telemetry unavailable\r\n");
        if (length > 0 && (size_t)length < sizeof(buffer))
            AppLog_Write(buffer, (uint16_t)length, 100);

        length = snprintf(buffer, sizeof(buffer), "Arm readiness: %s\r\n", readiness);
        if (length > 0 && (size_t)length < sizeof(buffer))
            AppLog_Write(buffer, (uint16_t)length, 100);

        UWB_RangeSnapshot uwb = {0};
        if (!UWB_RangeGetSnapshot(&uwb))
            length = snprintf(buffer, sizeof(buffer), "UWB: unavailable\r\n");
        else if (uwb.init_result > 0)
            length = snprintf(buffer, sizeof(buffer), "UWB: starting\r\n");
        else if (uwb.init_result < 0)
            length = snprintf(buffer, sizeof(buffer), "UWB: unavailable\r\n");
        else if (uwb.valid && (uint32_t)(HAL_GetTick() - uwb.last_update_ms) < 1000U)
        {
            if (uwb.rssi_valid)
                length = snprintf(buffer, sizeof(buffer), "UWB: %ld.%03ld m | Signal: %d dBm\r\n",
                    (long)(uwb.distance_mm / 1000), (long)(uwb.distance_mm % 1000),
                    (int)(uwb.rssi_q8 / 256));
            else
                length = snprintf(buffer, sizeof(buffer), "UWB: %ld.%03ld m\r\n",
                    (long)(uwb.distance_mm / 1000), (long)(uwb.distance_mm % 1000));
        }
        else
            length = snprintf(buffer, sizeof(buffer), "UWB: no range\r\n");
        if (length > 0 && (size_t)length < sizeof(buffer))
            AppLog_Write(buffer, (uint16_t)length, 100);

        if (uwb.init_result == 0) {
            bool fresh = uwb.valid &&
                (uint32_t)(HAL_GetTick() - uwb.last_update_ms) < 1000U;
            if (!fresh || !uwb.pdoa_valid)
                length = snprintf(buffer, sizeof(buffer), "UWB angle: no valid phase\r\n");
            else {
                /* Integer formatting: embedded printf has no float support. */
                long phase_mdeg = (long)((float)uwb.pdoa_raw * 27.9764548f);
                if (uwb.angle_valid) {
                    long magnitude = uwb.bearing_mdeg < 0 ?
                        -(long)uwb.bearing_mdeg : (long)uwb.bearing_mdeg;
                    length = snprintf(buffer, sizeof(buffer), "UWB angle approx: %s%ld.%01ld deg\r\n",
                        uwb.bearing_mdeg < 0 ? "-" : "+", magnitude / 1000,
                        (magnitude % 1000) / 100);
                }
                else
                    length = snprintf(buffer, sizeof(buffer),
                        "UWB phase: %ld mdeg | bearing: %s\r\n", phase_mdeg,
                        !uwb.pdoa_filtered_valid ? "filter warming up" :
                        uwb.angle_calibrated ? "invalid geometry" : "send uwb zero facing target");
            }
            if (length > 0 && (size_t)length < sizeof(buffer))
                AppLog_Write(buffer, (uint16_t)length, 100);
        }

#if APP_CAMERA_ENABLED
        length = CameraSnapshot_FormatStatus(buffer, sizeof(buffer));
        if (length > 0 && (size_t)length < sizeof(buffer))
            AppLog_Write(buffer, (uint16_t)length, 100);
#endif

        osDelay(1000);
    }
  /* USER CODE END BLUETOOTH */
}

/* USER CODE BEGIN Header_led_blink1 */
/**
* @brief Function implementing the led_blink thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_led_blink1 */
void led_blink1(void *argument)
{
  /* USER CODE BEGIN led_blink1 */
    FC_Telemetry_t fc;
    for (;;) {
        HAL_GPIO_TogglePin(GPIOI, GPIO_PIN_1);
        if (!LED_Strip_IsBusy()) {
            const bool received = MAVLink_GetTelemetry(&fc);
            const uint32_t now = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
            const FC_ArmStatus status = received ? FC_GetArmStatus(&fc, now) : FC_ARM_DISCONNECTED;
            const bool show_green = status == FC_ARM_READY || status == FC_ARM_ALREADY_ARMED;
            uint8_t red = show_green ? 0U : 255U;
            uint8_t green = show_green ? 255U : 0U;
            uint8_t blue = 0U;
            if (status == FC_ARM_ALREADY_ARMED) {
                if (fc.guided_motion == FC_GUIDED_MOTION_FORWARD) {
                    red = 0U;
                    green = 0U;
                    blue = 255U;
                } else if (fc.guided_motion == FC_GUIDED_MOTION_RETURN) {
                    red = 255U;
                    green = 45U;
                    blue = 145U;
                }
            }

            for (uint16_t i = 0; i < STATUS_LED_COUNT; i += STATUS_LED_STEP)
                LED_Strip_Set(i, red, green, blue, 100U);
            LED_Strip_Show();
        }
        osDelay(500);
    }
  /* USER CODE END led_blink1 */
}

/* USER CODE BEGIN Header_StartMavlinkTask */
/**
* @brief Function implementing the mavlinkTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartMavlinkTask */
void StartMavlinkTask(void *argument)
{
  /* USER CODE BEGIN StartMavlinkTask */
  /* Infinite loop */
  MAVLink_Task();
  /* USER CODE END StartMavlinkTask */
}

/* USER CODE BEGIN Header_StartGpsTask */
/**
* @brief Function implementing the gpsTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartGpsTask */
void StartGpsTask(void *argument)
{
  /* USER CODE BEGIN StartGpsTask */
  // Keep reception responsive while the lower-priority Bluetooth task prints.
  osThreadSetPriority(osThreadGetId(), osPriorityNormal);
  GPS_RawTask();
  /* USER CODE END StartGpsTask */
}

/* USER CODE BEGIN Header_audio */
/**
* @brief Function implementing the audio1 thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_audio */
void audio(void *argument)
{
  /* USER CODE BEGIN audio */
  FC_Telemetry_t telemetry;
  uint32_t last_mode = UINT32_MAX; /* No mode has been announced yet. */
  FC_GuidedMotion last_motion = FC_GUIDED_MOTION_NONE;
  const uint8_t volume_percent = 80U;
  AudioPlayer_Play("0:/sound1.wav", volume_percent);
  for (;;)
  {
    if (MAVLink_GetTelemetry(&telemetry) &&
        telemetry.heartbeat_count != 0U)
    {
      const FC_GuidedMotion motion = telemetry.connected && telemetry.armed ?
          telemetry.guided_motion : FC_GUIDED_MOTION_NONE;
      if (motion != last_motion) {
        last_motion = motion;
        if (motion == FC_GUIDED_MOTION_FORWARD)
          AudioPlayer_Play("0:/patrol.wav", volume_percent);
        else if (motion == FC_GUIDED_MOTION_RETURN)
          AudioPlayer_Play("0:/return.wav", volume_percent);
      }

      if (telemetry.flight_mode != last_mode) {
        /* Remember first, so a missing WAV will not cause repeated attempts. */
        last_mode = telemetry.flight_mode;
        /* ArduPilot Copter mode IDs: 2 = Alt Hold, 5 = Loiter. */
        if (last_mode == 2U)
          AudioPlayer_Play("0:/althold.wav", volume_percent);
        else if (last_mode == 5U)
          AudioPlayer_Play("0:/loiter.wav", volume_percent);
      }
    }
    osDelay(20);
  }
  /* USER CODE END audio */
}

/* USER CODE BEGIN Header_StartThermalTask */
/**
 * @brief Thermal acquisition task; sensor driver has not been supplied yet.
 */
/* USER CODE END Header_StartThermalTask */
void StartThermalTask(void *argument)
{
  /* USER CODE BEGIN StartThermalTask */
  (void)argument;
  /* Integrate camera initialization and acquisition here using hi2c1.
   * Acquire i2c1MutexHandle around each complete I2C operation; release it
   * before temperature calculations, frame waits, logging or display work.
   * There is deliberately no camera traffic until its driver is imported.
    OV2640 SCCB and MLX90640 register operations share this mutex. */
   MLX_I2C_DmaInit();
   MLX90640_I2CInit();
  thermal_test_run();
  
  /* USER CODE END StartThermalTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
void LD6002(void *argument)
{
  /* USER CODE BEGIN LD6002_Task */
  LD6002_Task(argument);      /* never returns */
  for (;;) osDelay(1000); 
  /* USER CODE END LD6002_Task */
}
/* USER CODE END Application */

