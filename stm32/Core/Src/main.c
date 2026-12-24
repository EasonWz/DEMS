/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "ring_buffer.h"
#include "frame.h"
#include "frame_decoder.h"
#include "request_handler.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* 串口接收环形缓冲区容量（字节） */
#define UART_RX_RING_SIZE    256U
/* 单帧发送超时（毫秒） */
#define UART_TX_TIMEOUT_MS   100U

/*
 * 故障注入测试开关（用于 Task 07 硬件验收，正常使用时全部保持 0）。
 * 也可通过编译选项 -D 覆盖，例如 -DSTM32_TEST_DROP_RESPONSES=1U。
 */
/* 丢弃前 N 次 PONG 响应（不下发到串口） */
#ifndef STM32_TEST_DROP_RESPONSES
#define STM32_TEST_DROP_RESPONSES      0U
#endif
/* 前 N 次 PONG 响应用错误 SEQ（原 SEQ + 1）发送 */
#ifndef STM32_TEST_BAD_SEQ_RESPONSES
#define STM32_TEST_BAD_SEQ_RESPONSES   0U
#endif
/* 前 N 次 PONG 响应破坏 CRC 后发送 */
#ifndef STM32_TEST_BAD_CRC_RESPONSES
#define STM32_TEST_BAD_CRC_RESPONSES   0U
#endif
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
UART_HandleTypeDef huart1;

/* USER CODE BEGIN PV */
/* 环形缓冲区及其存储区（应用层私有） */
static uint8_t uart_rx_storage[UART_RX_RING_SIZE];
static ring_buffer_t uart_rx_rb;
/* HAL_UART_Receive_IT 单字节接收暂存 */
static uint8_t uart_rx_byte;
/* 缓冲区溢出（写入被拒绝）次数，中断中累加 */
volatile uint32_t uart_rx_overflow_count = 0U;

/* 二进制协议帧解码器与接收端请求处理/去重实例 */
static frame_decoder_t frame_dec;
static request_handler_t req_handler;
static frame_t rx_frame;
static frame_t tx_resp_frame;
static uint8_t tx_frame_buf[FRAME_MAX_SIZE];

/* 通信统计变量（便于调试观察） */
volatile uint32_t ping_request_count = 0U;   /* 收到的合法 PING 请求数（含重复） */
volatile uint32_t pong_tx_count = 0U;        /* 成功发送的 PONG 响应数 */
volatile uint32_t ping_business_count = 0U;  /* 业务实际执行次数（去重后） */
volatile uint32_t crc_error_count = 0U;      /* CRC 错误帧数 */
volatile uint32_t invalid_frame_count = 0U;  /* 其他非法帧数 */

/* 故障注入计数器（测试开关剩余次数） */
static uint32_t fault_drop_remaining = STM32_TEST_DROP_RESPONSES;
static uint32_t fault_bad_seq_remaining = STM32_TEST_BAD_SEQ_RESPONSES;
static uint32_t fault_bad_crc_remaining = STM32_TEST_BAD_CRC_RESPONSES;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART1_UART_Init(void);
/* USER CODE BEGIN PFP */
static uint32_t uart_echo_enter_critical(void);
static void uart_echo_exit_critical(uint32_t primask);
static void uart_echo_start_rx(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/**
  * @brief  进入临界区（保存并恢复 PRIMASK，支持嵌套）
  * @retval 进入前的中断屏蔽状态
  */
static uint32_t uart_echo_enter_critical(void)
{
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  return primask;
}

/**
  * @brief  退出临界区，恢复进入前的中断屏蔽状态
  */
static void uart_echo_exit_critical(uint32_t primask)
{
  __set_PRIMASK(primask);
}

/**
  * @brief  启动一次 USART1 单字节中断接收
  */
static void uart_echo_start_rx(void)
{
  (void)HAL_UART_Receive_IT(&huart1, &uart_rx_byte, 1U);
}

/**
  * @brief  编码并发送 PONG 响应（主循环上下文，阻塞发送允许）
  * @note   故障注入开关在此处生效：错误 SEQ / 坏 CRC / 丢弃响应。
  */
static void stm32_send_response(const frame_t *resp)
{
  uint8_t type = resp->type;
  uint16_t seq = resp->seq;
  uint16_t len = resp->len;
  const uint8_t *payload = (len > 0U) ? resp->payload : NULL;
  int n;

  if (fault_bad_seq_remaining > 0U)
  {
    /* 注入错误 SEQ：Linux 端应忽略该响应并等待/重传 */
    seq = (uint16_t)(seq + 1U);
    fault_bad_seq_remaining--;
  }

  n = frame_encode(type, seq, payload, len, tx_frame_buf, sizeof(tx_frame_buf));
  if (n < 0)
  {
    invalid_frame_count++;
    return;
  }

  if (fault_bad_crc_remaining > 0U)
  {
    /* 破坏帧尾 CRC 低字节：Linux 端应检测到 CRC 错误并重传 */
    tx_frame_buf[n - 1] ^= 0xFFU;
    fault_bad_crc_remaining--;
  }

  if (fault_drop_remaining > 0U)
  {
    /* 模拟响应丢失：不写入串口 */
    fault_drop_remaining--;
    return;
  }

  if (HAL_UART_Transmit(&huart1, tx_frame_buf, (uint16_t)n,
                        UART_TX_TIMEOUT_MS) == HAL_OK)
  {
    pong_tx_count++;
  }
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  /* 初始化串口接收环形缓冲区 */
  if (rb_init(&uart_rx_rb, uart_rx_storage, sizeof(uart_rx_storage)) != RB_OK)
  {
    Error_Handler();
  }

  /* 启动第一次中断接收，后续由接收完成回调重新启动 */
  uart_echo_start_rx();

  /* 初始化二进制帧解码器与接收端请求处理器 */
  frame_decoder_init(&frame_dec);
  request_handler_init(&req_handler);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    uint8_t data;
    uint32_t primask;
    int ret;
    int rc;

    /* 临界区内访问与中断共享的环形缓冲区 */
    primask = uart_echo_enter_critical();
    ret = rb_pop(&uart_rx_rb, &data);
    uart_echo_exit_critical(primask);

    if (ret == RB_OK)
    {
      /* 逐字节送入二进制帧解码器（含 CRC 校验与错误重同步） */
      rc = frame_decode_byte(&frame_dec, data, &rx_frame);

      if (rc == FRAME_DECODER_FRAME_READY)
      {
        /* 业务处理：PING 请求回复同 SEQ 的 PONG；重复请求只回复不重复执行 */
        int hrc = request_handler_handle(&req_handler, &rx_frame, &tx_resp_frame);

        if (hrc >= 0)
        {
          ping_request_count++;
          ping_business_count = req_handler.business_count;
          stm32_send_response(&tx_resp_frame);
        }
        /* 非 PING 报文（hrc < 0）忽略且不回复 */
      }
      else if (rc < 0)
      {
        /* 错误帧不回复，解码器已自动重同步 */
        if (rc == FRAME_DECODER_ERR_CRC)
        {
          crc_error_count++;
        }
        else
        {
          invalid_frame_count++;
        }
      }
    }
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOA_CLK_ENABLE();

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
/**
  * @brief  串口接收完成回调（中断上下文）
  * @note   仅做入队与重新启动接收；禁止阻塞发送、printf 和协议解析。
  *         主循环访问环形缓冲区时已关中断，因此此处无需再加临界区。
  */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    if (rb_push(&uart_rx_rb, uart_rx_byte) != RB_OK)
    {
      /* 缓冲区已满：丢弃新字节、保留已有数据，并累计溢出次数 */
      uart_rx_overflow_count++;
    }

    /* 重新启动下一次单字节中断接收 */
    uart_echo_start_rx();
  }
}

/**
  * @brief  串口错误回调（中断上下文）
  * @note   溢出(ORE)等阻塞类错误会中止接收，需重新启动以保证系统恢复；
  *         非阻塞类错误接收仍在继续，此时不重复启动。
  */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    if (huart->RxState == HAL_UART_STATE_READY)
    {
      uart_echo_start_rx();
    }
  }
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
