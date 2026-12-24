# Task 07 二进制协议双板通信 — 硬件验收测试（用例 01~10）

> 本文件记录真实硬件联调步骤与验收标准，需要在 RK3506 板与 STM32F103 板连接后按顺序执行。

## 1. 测试前准备

### 1.1 硬件连接

- RK3506 `/dev/ttyS1`（TX/RX/GND）与 STM32 USART1（PA9=TX、PA10=RX、GND）交叉连接并共地。
- 串口参数：115200，8N1，无流控。

### 1.2 编译与部署

**STM32 端**

```bash
cd stm32
cmake --preset Debug
cmake --build --preset Debug
# 将 build/Debug/stm32.hex 烧录到 STM32
```

**RK3506 端**（在 Linux 构建环境中）

```bash
cd linux
make clean && make            # 默认初始 SEQ=0
# 用例 02 使用：make clean && make INITIAL_SEQ=65530
# 将 build/dems 拷贝到 RK3506 并运行
```

### 1.3 STM32 故障注入开关（软件测试开关）

位于 `stm32/Core/Src/main.c` 的 `USER CODE BEGIN PD` 区域，正常使用时全部为 `0`：

| 宏 | 含义 | 可用取值 |
|---|---|---|
| `STM32_TEST_DROP_RESPONSES` | 丢弃前 N 次 PONG 响应（不写串口） | 0/1/2/3 |
| `STM32_TEST_BAD_SEQ_RESPONSES` | 前 N 次 PONG 响应使用错误 SEQ（原 SEQ+1） | 0/1 |
| `STM32_TEST_BAD_CRC_RESPONSES` | 前 N 次 PONG 响应破坏 CRC 后再发送 | 0/1 |

修改宏后需重新编译并烧录 STM32；测试结束后恢复为 0 并重新烧录。
（也可用编译选项 `-D` 覆盖，例如 `-DSTM32_TEST_DROP_RESPONSES=1U`。）

### 1.4 调试可观测变量

STM32（调试器 Watch 窗口）：

- `uart_rx_overflow_count`：环形缓冲区溢出次数
- `ping_request_count`：收到的合法 PING 请求数（含重复请求）
- `pong_tx_count`：成功发送的 PONG 响应数
- `ping_business_count`：业务实际执行次数（重复 PING 不增加）
- `crc_error_count` / `invalid_frame_count`：CRC 错误 / 其他非法帧数

Linux 端退出时打印统计项：
`Request Count / TX Count / Success Count / Retry Count / Timeout Count / CRC Error / Invalid Frame / IO Error / Success Rate / Min-Max-Average RTT`。

---

## 2. 测试用例

### 01 正常连续通信 100 次

| 项 | 内容 |
|---|---|
| 配置 | STM32 故障开关全 0；Linux `INITIAL_SEQ=0` |
| 步骤 | 启动 Linux 程序，连续运行 ≥100 个周期后按 Ctrl+C |
| 预期 | 每行输出 `SEQ=n | RX PONG | RTT x.xx ms`；统计 `Request Count=100`、`Success Count=100`、`Success Rate=100.00%`、`Retry Count=0`、`Timeout Count=0`、`CRC Error=0`、`Invalid Frame=0`、`IO Error=0`；STM32 `ping_business_count=100`、`ping_request_count=100`、`uart_rx_overflow_count=0` |

### 02 从 SEQ=65530 开始通信

| 项 | 内容 |
|---|---|
| 配置 | Linux：`make clean && make INITIAL_SEQ=65530`；STM32 开关全 0 |
| 步骤 | 启动程序运行约 10 秒；观察日志中的 SEQ |
| 预期 | SEQ 依次为 `65530, 65531, 65532, 65533, 65534, 65535, 0, 1, ...` 正常回绕；全部 `RX PONG`，无重传/超时，成功率 100% |

### 03 STM32 人为丢弃第一次响应

| 项 | 内容 |
|---|---|
| 配置 | STM32：`#define STM32_TEST_DROP_RESPONSES 1U`，重新编译烧录 |
| 步骤 | 重启 STM32，启动 Linux 程序运行数秒 |
| 预期 | 第 1 个逻辑请求先出现 `RETRY 1/2`，随后重传得到 `RX PONG`；日志 SEQ 不变；统计 `Retry Count=1`、`Timeout Count=0`；STM32 `ping_business_count` 只增加 1（重复 PING 未重复执行业务）；后续请求正常 |

### 04 STM32 人为丢弃前两次响应

| 项 | 内容 |
|---|---|
| 配置 | STM32：`#define STM32_TEST_DROP_RESPONSES 2U`，重新编译烧录 |
| 步骤 | 同上，运行数秒 |
| 预期 | 第 1 个逻辑请求出现 `RETRY 1/2` → `RETRY 2/2` → `RX PONG`（第二次重传成功）；SEQ 三次发送保持一致；STM32 `ping_business_count` 对该请求只计 1 次；`Timeout Count=0` |

### 05 STM32 丢弃某次请求的全部响应

| 项 | 内容 |
|---|---|
| 配置 | STM32：`#define STM32_TEST_DROP_RESPONSES 3U`，重新编译烧录 |
| 步骤 | 重启 STM32，启动 Linux 观察前 3 秒（第一个逻辑请求 = 首发 + 2 次重传共 3 次响应全部丢失） |
| 预期 | 第 1 个逻辑请求依次 `RETRY 1/2`、`RETRY 2/2`、`TIMEOUT`；`Timeout Count=1`、`Retry Count=2`；下一逻辑请求自动正常 `RX PONG`，SEQ 正常递增；STM32 `ping_business_count` 对该请求只计 1 次 |

### 06 STM32 发送错误 SEQ

| 项 | 内容 |
|---|---|
| 配置 | STM32：`#define STM32_TEST_BAD_SEQ_RESPONSES 1U`，重新编译烧录 |
| 步骤 | 重启 STM32，启动 Linux 运行数秒 |
| 预期 | 第 1 次响应 SEQ 错误被 Linux 过滤（无 RX PONG 日志、不报 CRC/Invalid 错）；等待窗口 100ms 超时后 `RETRY 1/2` 重传；第 2 次响应 SEQ 正确并 `RX PONG`；`Retry Count=1`、`Success Count` 正常；STM32 业务不重复增加 |

### 07 STM32 发送 CRC 错误的响应

| 项 | 内容 |
|---|---|
| 配置 | STM32：`#define STM32_TEST_BAD_CRC_RESPONSES 1U`，重新编译烧录 |
| 步骤 | 重启 STM32，启动 Linux 运行数秒 |
| 预期 | 第 1 次响应被帧解码器判为 CRC 错误，不计入成功；窗口超时后 `RETRY 1/2` 重传；第 2 次响应正常 `RX PONG`；统计 `CRC Error=1`、`Retry Count=1`、`Timeout Count=0`；STM32 业务只执行一次 |

### 08 运行过程中复位 STM32

| 项 | 内容 |
|---|---|
| 配置 | 故障开关全 0，正常通信中 |
| 步骤 | 运行 Linux 程序，通信正常时按 STM32 复位键，待其启动后继续观察数秒 |
| 预期 | Linux 程序不崩溃、不退出；复位期间可能出现 `RETRY` / `TIMEOUT`（取决于复位时长）；STM32 启动完成后下一逻辑请求自动 `RX PONG` 恢复通信；之后成功率保持 100%（累计统计中包含复位期间的失败） |

### 09 暂时断开一根串口信号线再恢复

| 项 | 内容 |
|---|---|
| 配置 | 故障开关全 0，正常通信中 |
| 步骤 | 运行 Linux 程序，断开 TX 或 RX 任意一根信号线数秒后重新接好（保持 GND 连接） |
| 预期 | Linux 程序保持运行不崩溃；断开期间报告重传/最终超时；重新接好后自动恢复 `RX PONG`，后续日志与统计正常；`IO Error` 计数可为 0（信号线断开时表现为无数据/超时） |

### 10 Ctrl+C 退出

| 项 | 内容 |
|---|---|
| 配置 | 正常通信中 |
| 步骤 | 在 Linux 终端按 Ctrl+C |
| 预期 | 程序立即（≤约 100ms）有序退出，退出码 0；打印完整 `Communication Statistics`（Request/TX/Success/Retry/Timeout/CRC Error/Invalid Frame/IO Error/Success Rate/Min-Max-Average RTT）；串口已关闭（再次启动程序可正常打开 `/dev/ttyS1`，无占用错误） |

---

## 3. 回归检查（可选）

- 每次测试结束后，把 STM32 故障注入宏恢复为 `0` 并重新编译烧录。
- 主机侧也可先运行已有软件测试：
  - `tests/comm_sim_test.c`（丢包/重传恢复/去重）
  - `tests/ping_tracker_retry_test.c`（重传状态机）
  - `tests/request_handler_test.c`（接收端去重）
