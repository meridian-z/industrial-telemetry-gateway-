# 多协议工业边缘遥测系统通信协议规范（v1.0）

本文档定义了 **边缘感知层（ESP32-S3 / STM32F103C8T6）↔ Go 汇聚网关层 ↔ C++17 Qt6 上位机层** 之间的统一通信协议规范，同时覆盖**紧凑二进制帧（面向 MCU/嵌入式南向链路）**与**长度前缀 JSON 帧 / Protobuf Schema（面向网关北向与上位机联调）**。

> 与本文档 1:1 对应的 gRPC / Protobuf 契约定义见 [`proto/v1/telemetry.proto`](../proto/v1/telemetry.proto)。

---

## 1. 分层链路与编码选型

| 链路方向 | 通信节点 | 物理/传输层 | 默认帧格式 | 设计考量 |
| :--- | :--- | :--- | :--- | :--- |
| 南向（节点 C → 网关） | STM32F103C8T6 (`NODE_BUS_C`) | UART / USB-CDC 串口 | **紧凑二进制帧** | 20KB RAM 零堆分配解析、CRC16 抗干扰、高吞吐工业总线转发 |
| 南向（节点 B → 网关） | ESP32-S3 (`NODE_SENSOR_AUDIO_B`) | Wi-Fi TCP 长连接（UART 备用） | **紧凑二进制帧**（支持 JSON 调试模式） | 50–100Hz MPU6050 姿态流与低延迟音频告警控制 |
| 南向（节点 A → 网关） | ESP32-S3 (`NODE_CAM_A`) | Wi-Fi TCP 双通道（控制/元数据 + MJPEG/JPEG 流） | 元数据走标准二进制帧；图像载荷走独立流通道 | 避免单帧 20–100KB JPEG 阻塞传感与总线实时通道 |
| 北向（网关 ↔ 上位机） | Go 网关 ↔ Windows Qt6 Widgets | TCP 长连接 / gRPC 双向流 | **4B 大端长度前缀 JSON 帧** 或 **gRPC/Protobuf** | 严格防粘包/拆包、强类型解耦、支持 SQLite 断网续传补发标记 |

---

## 2. 通用约定与枚举定义

### 2.1 字节序与时间戳约定
- **二进制帧载荷与帧头整数/浮点数**：统一采用 **小端序（Little-Endian, IEEE 754 `float32`）**，与 Cortex-M3（STM32F103）、Xtensa LX7（ESP32-S3）及 x86-64（Windows/Go）原生内存布局一致。
- **JSON 帧网络长度前缀**：采用网络标准 **4 字节无符号大端序（`uint32` Big-Endian）**。
- **时间戳校时策略**：
  - `timestamp_ms`（`uint64`）：边缘节点若已通过 NTP / 网关授时，填 Unix UTC 毫秒；若未授时（如 STM32 上电初期），填节点本地开机单调毫秒 `uptime_ms`。
  - `gateway_rx_ms`（`uint64`）：Go 网关收到数据帧时刻的 Unix UTC 毫秒，用于三端统一时间轴对齐及 SQLite 断网续传排序。

### 2.2 节点 ID 与类型枚举

| `node_id` | 常量名 | `node_type` (二进制 / JSON) | 对应硬件 |
| :--- | :--- | :--- | :--- |
| `0x00` | `NODE_GATEWAY` | `4` / `"gateway"` | Go 汇聚网关（或广播目标） |
| `0x01` | `NODE_CAM_A` | `1` / `"cam"` | ESP32-S3 + GC2640 视觉节点 |
| `0x02` | `NODE_SENSOR_AUDIO_B` | `2` / `"sensor_audio"` | ESP32-S3 + RCWL-1605 + MPU6050 + INMP441 + MAX98357A |
| `0x03` | `NODE_BUS_C` | `3` / `"bus"` | STM32F103C8T6 + RS-485 (Modbus-RTU) + TJA1050 (CAN) |
| `0x10`–`0xFE` | 预留扩展 | — | 多节点横向扩展 |

### 2.3 消息类型表 (`msg_type`)

| `msg_type` (Hex) | JSON 字符串枚举 | 方向 | 说明 |
| :--- | :--- | :--- | :--- |
| `0x01` | `"NODE_HEARTBEAT"` | 上行 / 网关推送 | 节点心跳与在线状态包 |
| `0x02` | `"IMU_ATTITUDE"` | 上行（节点 B） | MPU6050 六轴姿态与原始惯导包 |
| `0x03` | `"ULTRASONIC_ALERT"` | 上行（节点 B） | RCWL-1605 超声波测距与分级告警包 |
| `0x04` | `"INDUSTRIAL_BUS_FRAME"` | 上行（节点 C） | 工业总线原始帧（RS-485 Modbus-RTU / CAN） |
| `0x05` | `"AUDIO_STATUS"` | 上行（节点 B） | INMP441 麦克风电平/dB 与 MAX98357A 播报状态 |
| `0x06` | `"CAMERA_FRAME_META"` | 上行（节点 A） | GC2640 摄像头帧元数据（分辨率、FPS、时间戳） |
| `0x07` | `"CAMERA_FRAME_BINARY"` | 上行（节点 A，预留） | 摄像头 JPEG 二进制图像块（关联 `frame_id`） |
| `0x80` | `"CMD_ACK"` | 双向回执 | 下行控制指令通用执行应答 |
| `0x84` | `"INDUSTRIAL_BUS_TX_CMD"` | 下行（→ 节点 C） | 工业总线指令转发包（RS-485 Modbus-RTU / CAN） |
| `0x85` | `"AUDIO_CTRL_CMD"` | 下行（→ 节点 B） | MAX98357A 喇叭播放、告警音触发与音量控制 |
| `0x86` | `"CAMERA_CTRL_CMD"` | 下行（→ 节点 A，预留） | 摄像头分辨率、FPS、质量与推流启停控制 |

---

## 3. 通用帧封装格式

### 3.1 紧凑二进制帧（Binary Frame，固定开销 20 字节）

```text
+--------+---------+----------+---------+-------+--------+--------------+-------------+---------------+--------+
|  sync  | version | msg_type | node_id | flags |  seq   | timestamp_ms | payload_len |    payload    | crc16  |
|   2B   |   1B    |    1B    |   1B    |  1B   |   2B   |      8B      |     2B      |      N B      |   2B   |
+--------+---------+----------+---------+-------+--------+--------------+-------------+---------------+--------+
  0xAA55     0x01     uint8      uint8    bitmask uint16     uint64 LE     uint16 LE     Business Data  Modbus
```

| 字节偏移 | 字段名 | 类型 | 说明 |
| :--- | :--- | :--- | :--- |
| `0..1` | `sync` | `uint8[2]` | 固定同步头：`0xAA`, `0x55` |
| `2` | `version` | `uint8` | 协议版本号，当前固定 `0x01` |
| `3` | `msg_type` | `uint8` | 消息类型，见 2.3 节 |
| `4` | `node_id` | `uint8` | 源节点 ID（上行）或目标节点 ID（下行） |
| `5` | `flags` | `uint8` | `bit0`: `ACK_REQ`（需返回 `0x80`）；`bit1`: `REPLAYED`（断网续传补发）；`bit2..7`: 保留填 0 |
| `6..7` | `seq` | `uint16` LE | 单调递增包序号（回绕 `0..65535`），用于丢包率统计与 `CMD_ACK` 关联 |
| `8..15` | `timestamp_ms` | `uint64` LE | 节点采集/发送时间戳（ms） |
| `16..17` | `payload_len` | `uint16` LE | `payload` 长度 `N`（常规遥测/控制帧上限 `1024` 字节） |
| `18..(18+N-1)` | `payload` | `uint8[N]` | 具体业务载荷（见第 4 节） |
| `(18+N)..(19+N)` | `crc16` | `uint16` LE | **CRC-16/MODBUS**（多项式 `0xA001`，初值 `0xFFFF`），校验范围：`version`（offset `2`）至 `payload` 末尾 |

### 3.2 长度前缀 JSON 帧（北向 TCP / 调试通道）

线缆格式：

```text
+--------------------------+----------------------------------------+
|  frame_length (4B BE)    |     UTF-8 JSON Envelope (Length B)     |
+--------------------------+----------------------------------------+
```

单包 JSON 上限 `65536` 字节（64 KB）。通用信封结构：

```json
{
  "version": 1,
  "msg_type": "NODE_HEARTBEAT",
  "node_id": 2,
  "node_type": "sensor_audio",
  "seq": 1024,
  "timestamp_ms": 1765866000123,
  "gateway_rx_ms": 1765866000138,
  "replayed": false,
  "payload": {}
}
```

---

## 4. 核心业务数据包详细定义

### 4.1 节点心跳与在线状态包 (`0x01` / `NODE_HEARTBEAT`)

- **发送策略**：边缘节点每 `2000 ms` 主动上报一次；Go 网关维护节点注册表，超过 `6000 ms`（3 个周期）未收到任何帧即判定 `OFFLINE`，由网关主动合成 `status = "OFFLINE"` 状态包推送至 Qt 上位机。
- **二进制载荷（固定 24 字节）**：

| 偏移 | 字段名 | 类型 | 说明 |
| :--- | :--- | :--- | :--- |
| `0` | `node_type` | `uint8` | `1=cam`, `2=sensor_audio`, `3=bus`, `4=gateway` |
| `1` | `status` | `uint8` | `0=OFFLINE`, `1=ONLINE`, `2=DEGRADED`, `3=FAULT` |
| `2` | `rssi_dbm` | `int8` | Wi-Fi 信号强度（dBm）；有线/串口节点填 `-127` |
| `3` | `fw_major` | `uint8` | 固件主版本号 |
| `4` | `fw_minor` | `uint8` | 固件次版本号 |
| `5` | `fw_patch` | `uint8` | 固件修订号 |
| `6..7` | `cpu_temp_c_x100` | `int16` LE | 芯片温度 ×100（如 `4125` = 41.25°C）；不支持填 `-32768` |
| `8..11` | `uptime_sec` | `uint32` LE | 节点连续运行时长（秒） |
| `12..15` | `free_heap_bytes` | `uint32` LE | 当前可用堆内存（字节） |
| `16..19` | `error_flags` | `uint32` LE | 故障位掩码（`0`=无故障；bit0=传感器初始化失败，bit1=总线超时，bit2=内存告警，bit3=外设掉线） |
| `20..23` | `reserved` | `uint32` LE | 保留填 `0` |

- **JSON 示例**：

```json
{
  "version": 1,
  "msg_type": "NODE_HEARTBEAT",
  "node_id": 2,
  "node_type": "sensor_audio",
  "seq": 42,
  "timestamp_ms": 1765866002000,
  "gateway_rx_ms": 1765866002011,
  "replayed": false,
  "payload": {
    "status": "ONLINE",
    "uptime_sec": 3600,
    "rssi_dbm": -54,
    "free_heap_bytes": 184320,
    "cpu_temp_c": 41.25,
    "error_flags": 0,
    "fw_version": "0.1.0"
  }
}
```

---

### 4.2 MPU6050 姿态包 (`0x02` / `IMU_ATTITUDE`)

- **来源节点**：节点 B（ESP32-S3 + MPU6050），建议上报频率 `20–50 Hz`（高频采样可本地滤波后降采样推送）。
- **物理量单位约定**：欧拉角为度（`deg`，Roll `[-180, 180]`、Pitch `[-90, 90]`、Yaw `[-180, 180]`）；三轴加速度为重力加速度倍数（`g`，`1g = 9.80665 m/s²`）；三轴角速度为度每秒（`deg/s`）。
- **二进制载荷（固定 40 字节）**：

| 偏移 | 字段名 | 类型 | 说明 |
| :--- | :--- | :--- | :--- |
| `0..3` | `roll_deg` | `float32` LE | 横滚角 Roll（deg） |
| `4..7` | `pitch_deg` | `float32` LE | 俯仰角 Pitch（deg） |
| `8..11` | `yaw_deg` | `float32` LE | 偏航角 Yaw（deg） |
| `12..15` | `accel_x_g` | `float32` LE | X 轴线加速度（g） |
| `16..19` | `accel_y_g` | `float32` LE | Y 轴线加速度（g） |
| `20..23` | `accel_z_g` | `float32` LE | Z 轴线加速度（g） |
| `24..27` | `gyro_x_dps` | `float32` LE | X 轴角速度（deg/s） |
| `28..31` | `gyro_y_dps` | `float32` LE | Y 轴角速度（deg/s） |
| `32..35` | `gyro_z_dps` | `float32` LE | Z 轴角速度（deg/s） |
| `36..37` | `chip_temp_c_x100` | `int16` LE | MPU6050 内部温度 ×100（°C） |
| `38` | `sample_rate_hz` | `uint8` | 当前传感器输出频率（Hz） |
| `39` | `status_flags` | `uint8` | `bit0`: 已完成零偏校准；`bit1`: 融合滤波就绪；`bit2`: 量程饱和警告 |

- **JSON 示例**：

```json
{
  "version": 1,
  "msg_type": "IMU_ATTITUDE",
  "node_id": 2,
  "node_type": "sensor_audio",
  "seq": 1088,
  "timestamp_ms": 1765866002050,
  "gateway_rx_ms": 1765866002058,
  "replayed": false,
  "payload": {
    "roll_deg": 1.42,
    "pitch_deg": -0.85,
    "yaw_deg": 124.60,
    "accel_g": { "x": 0.015, "y": -0.024, "z": 0.998 },
    "gyro_dps": { "x": 0.12, "y": -0.08, "z": 0.03 },
    "chip_temp_c": 34.80,
    "sample_rate_hz": 50,
    "calibrated": true
  }
}
```

---

### 4.3 超声波测距与告警包 (`0x03` / `ULTRASONIC_ALERT`)

- **来源节点**：节点 B（ESP32-S3 + RCWL-1605），建议上报频率 `5–10 Hz`，触发告警级别跳变时立即上报。
- **告警级别 (`alarm_level`)**：
  - `0` (`"NORMAL"`)：安全距离，无告警
  - `1` (`"INFO"`)：目标进入关注区
  - `2` (`"WARNING"`)：低于预警阈值 `threshold_warn_cm`
  - `3` (`"CRITICAL"`)：低于危险阈值 `threshold_crit_cm`（可联动触发节点 B 喇叭告警）
- **二进制载荷（固定 16 字节）**：

| 偏移 | 字段名 | 类型 | 说明 |
| :--- | :--- | :--- | :--- |
| `0` | `sensor_id` | `uint8` | 超声波探头编号（默认 `0`） |
| `1` | `alarm_level` | `uint8` | `0=NORMAL`, `1=INFO`, `2=WARNING`, `3=CRITICAL` |
| `2` | `valid` | `uint8` | `1=有效测量`, `0=无回波/超量程/硬件故障` |
| `3` | `reserved` | `uint8` | 保留填 `0` |
| `4..7` | `distance_cm` | `float32` LE | 实测距离（cm）；无效时填 `-1.0` |
| `8..11` | `threshold_warn_cm` | `float32` LE | 当前预警阈值（cm），如 `80.0` |
| `12..15` | `threshold_crit_cm` | `float32` LE | 当前危险告警阈值（cm），如 `30.0` |

- **JSON 示例**：

```json
{
  "version": 1,
  "msg_type": "ULTRASONIC_ALERT",
  "node_id": 2,
  "node_type": "sensor_audio",
  "seq": 1089,
  "timestamp_ms": 1765866002100,
  "gateway_rx_ms": 1765866002106,
  "replayed": false,
  "payload": {
    "sensor_id": 0,
    "distance_cm": 24.6,
    "valid": true,
    "alarm_level": "CRITICAL",
    "threshold_warn_cm": 80.0,
    "threshold_crit_cm": 30.0
  }
}
```

---

### 4.4 工业总线原始帧包 (`0x04` 上行采集 / `0x84` 下行转发)

- **来源 / 目标节点**：节点 C（STM32F103C8T6 + RS-485 Modbus-RTU + TJA1050 CAN）。
- **设计要点**：上行总线抓取（`0x04` `INDUSTRIAL_BUS_FRAME`）与下行总线指令发送（`0x84` `INDUSTRIAL_BUS_TX_CMD`）共享完全一致的载荷结构，确保 Qt 上位机总线上行监控表格与下行调试发送器无缝映射。
- **二进制载荷（16 字节定长头 + `M` 字节原始数据）**：

| 偏移 | 字段名 | 类型 | RS-485 Modbus-RTU 语义 | CAN (TJA1050) 语义 |
| :--- | :--- | :--- | :--- | :--- |
| `0` | `bus_type` | `uint8` | `1` (`RS485_MODBUS_RTU`) | `2` (`CAN_STD_20A`) / `3` (`CAN_EXT_20B`) |
| `1` | `bus_channel` | `uint8` | RS-485 通道索引（默认 `0`） | CAN 通道索引（默认 `0`） |
| `2` | `direction` | `uint8` | `0=RX`（现场上行），`1=TX`（指令下发） | `0=RX`（总线接收），`1=TX`（总线发送） |
| `3` | `bus_flags` | `uint8` | `bit0`: `crc_ok`；`bit1`: Modbus 异常帧 | `bit0`: `is_extended`；`bit1`: `is_rtr` |
| `4..7` | `addr_or_can_id` | `uint32` LE | 从站地址 `slave_addr`（`0..247`） | 11-bit 标准 ID 或 29-bit 扩展 `can_id` |
| `8` | `func_code_or_dlc` | `uint8` | 功能码 `func_code`（如 `0x03`, `0x06`, `0x10`） | 数据长度码 `dlc`（`0..8`） |
| `9` | `payload_len` | `uint8` | 后续 PDU 数据字节数 `M`（`0..252`） | 后续数据字节数 `M`（等于 `dlc`，`0..8`） |
| `10..11` | `raw_crc16` | `uint16` LE | 原始 Modbus-RTU 帧末尾 2B CRC（TX 时填 `0` 由 STM32 自动计算） | 填 `0` |
| `12..15` | `bus_timestamp_us` | `uint32` LE | STM32 硬件定时器微秒戳（用于帧间隔分析） | STM32 硬件定时器微秒戳 |
| `16..(16+M-1)` | `raw_payload` | `uint8[M]` | Modbus PDU 数据域（功能码之后、CRC 之前） | CAN 数据域字节（`0..8` 字节） |

- **JSON 示例 A（RS-485 Modbus-RTU 读保持寄存器响应）**：

```json
{
  "version": 1,
  "msg_type": "INDUSTRIAL_BUS_FRAME",
  "node_id": 3,
  "node_type": "bus",
  "seq": 512,
  "timestamp_ms": 1765866002200,
  "gateway_rx_ms": 1765866002205,
  "replayed": false,
  "payload": {
    "bus_type": "RS485_MODBUS_RTU",
    "bus_channel": 0,
    "direction": "RX",
    "slave_addr": 1,
    "func_code": 3,
    "crc_ok": true,
    "raw_crc16_hex": "B9E4",
    "payload_hex": "0400FA012C",
    "bus_timestamp_us": 48291032
  }
}
```

- **JSON 示例 B（CAN 2.0A 标准帧）**：

```json
{
  "version": 1,
  "msg_type": "INDUSTRIAL_BUS_FRAME",
  "node_id": 3,
  "node_type": "bus",
  "seq": 513,
  "timestamp_ms": 1765866002215,
  "gateway_rx_ms": 1765866002219,
  "replayed": false,
  "payload": {
    "bus_type": "CAN_STD_20A",
    "bus_channel": 0,
    "direction": "RX",
    "can_id": 291,
    "can_id_hex": "0x123",
    "is_extended": false,
    "is_rtr": false,
    "dlc": 8,
    "payload_hex": "1122334455667788",
    "bus_timestamp_us": 48306110
  }
}
```

---

### 4.5 音频状态与下发控制包 (`0x05` 状态上行 / `0x85` 控制下行)

- **来源 / 目标节点**：节点 B（ESP32-S3 + INMP441 I2S 麦克风 + MAX98357A I2S 功放）。

#### (A) 上行：音频状态包 (`0x05` / `AUDIO_STATUS`，二进制载荷固定 24 字节)

| 偏移 | 字段名 | 类型 | 说明 |
| :--- | :--- | :--- | :--- |
| `0..3` | `mic_db_spl` | `float32` LE | 估算声压级（dB SPL，如 `35.0–110.0`） |
| `4..7` | `mic_dbfs` | `float32` LE | 相对数字满量程电平（dBFS，`-96.0 ~ 0.0`） |
| `8..11` | `rms_level` | `float32` LE | 归一化 RMS 采样电平（`0.0 ~ 1.0`） |
| `12..15` | `peak_level` | `float32` LE | 归一化峰值采样电平（`0.0 ~ 1.0`） |
| `16..19` | `sample_rate_hz` | `uint32` LE | 麦克风当前采样率（如 `16000`） |
| `20` | `speaker_state` | `uint8` | `0=IDLE`, `1=PLAYING_TONE`, `2=PLAYING_CLIP`, `3=MUTED` |
| `21` | `volume_pct` | `uint8` | 当前喇叭音量百分比（`0..100`） |
| `22` | `audio_flags` | `uint8` | `bit0`: `vad_active`（语音活动检测）；`bit1`: `noise_alarm`（环境噪声超限）；`bit2`: `mic_clipping`（削波） |
| `23` | `active_clip_id` | `uint8` | 当前正在播放的预置音频 ID（空闲为 `0`） |

```json
{
  "version": 1,
  "msg_type": "AUDIO_STATUS",
  "node_id": 2,
  "node_type": "sensor_audio",
  "seq": 1090,
  "timestamp_ms": 1765866002300,
  "gateway_rx_ms": 1765866002307,
  "replayed": false,
  "payload": {
    "mic_db_spl": 64.5,
    "mic_dbfs": -29.2,
    "rms_level": 0.035,
    "peak_level": 0.142,
    "sample_rate_hz": 16000,
    "vad_active": true,
    "noise_alarm": false,
    "speaker_state": "IDLE",
    "volume_pct": 75,
    "active_clip_id": 0
  }
}
```

#### (B) 下行：喇叭播放与告警控制包 (`0x85` / `AUDIO_CTRL_CMD`，二进制载荷固定 12 字节)

| 偏移 | 字段名 | 类型 | 说明 |
| :--- | :--- | :--- | :--- |
| `0` | `action` | `uint8` | `0=STOP`, `1=PLAY_ALARM_TONE`, `2=PLAY_PRESET_CLIP`, `3=SET_VOLUME`, `4=MUTE`, `5=UNMUTE` |
| `1` | `volume_pct` | `uint8` | 目标音量 `0..100`；填 `255` (`0xFF`) 表示保持当前音量 |
| `2` | `priority` | `uint8` | `0=NORMAL`（排队/忽略冲突），`1=HIGH_INTERRUPT`（立即打断当前播放） |
| `3` | `reserved` | `uint8` | 保留填 `0` |
| `4..5` | `clip_id` | `uint16` LE | 预置语音/告警音编号（`PLAY_PRESET_CLIP` 时有效） |
| `6..7` | `tone_freq_hz` | `uint16` LE | 蜂鸣/告警音频率（Hz，如 `1500`，`PLAY_ALARM_TONE` 时有效） |
| `8..11` | `duration_ms` | `uint32` LE | 持续播放时长（ms），`0` 表示循环播放直至下发 `STOP` |

```json
{
  "version": 1,
  "msg_type": "AUDIO_CTRL_CMD",
  "node_id": 2,
  "node_type": "sensor_audio",
  "seq": 3001,
  "timestamp_ms": 1765866002400,
  "payload": {
    "action": "PLAY_ALARM_TONE",
    "clip_id": 0,
    "tone_freq_hz": 1800,
    "duration_ms": 3000,
    "volume_pct": 85,
    "priority": "HIGH_INTERRUPT"
  }
}
```

---

### 4.6 摄像头帧元数据 (`0x06` / `CAMERA_FRAME_META`)

- **来源节点**：节点 A（ESP32-S3 + GC2640）。
- **解耦流架构**：`0x06` 元数据包仅承载轻量帧描述（32 字节），经由标准控制/遥测通道实时上报，用于上位机状态栏统计 FPS、丢帧率、分辨率与时间同步；实际 JPEG 像素载荷通过独立的 TCP 二进制流（`0x07`）或网关代理的 MJPEG/流式 gRPC 通道传输，并通过 `frame_id` 精确关联。
- **二进制载荷（固定 32 字节）**：

| 偏移 | 字段名 | 类型 | 说明 |
| :--- | :--- | :--- | :--- |
| `0` | `stream_id` | `uint8` | 摄像头流通道号（默认 `0`） |
| `1` | `pixel_format` | `uint8` | `1=JPEG`, `2=RGB565`, `3=GRAYSCALE` |
| `2` | `target_fps` | `uint8` | 目标采集帧率（FPS） |
| `3` | `jpeg_quality` | `uint8` | JPEG 质量参数（`0..63`，数值越小画质越高） |
| `4..5` | `width` | `uint16` LE | 图像宽度（px，如 `640`, `800`, `1600`） |
| `6..7` | `height` | `uint16` LE | 图像高度（px，如 `480`, `600`, `1200`） |
| `8..11` | `frame_id` | `uint32` LE | 单调递增帧编号，与图像二进制载荷关联 |
| `12..15` | `frame_size_bytes` | `uint32` LE | 对应帧压缩后字节数 |
| `16..19` | `fps` | `float32` LE | 节点端实测滑动平均帧率（FPS） |
| `20..27` | `capture_timestamp_ms` | `uint64` LE | 传感器完成该帧采集时的时间戳（ms） |
| `28..31` | `reserved` | `uint32` LE | 保留填 `0` |

- **JSON 示例**：

```json
{
  "version": 1,
  "msg_type": "CAMERA_FRAME_META",
  "node_id": 1,
  "node_type": "cam",
  "seq": 8820,
  "timestamp_ms": 1765866002500,
  "gateway_rx_ms": 1765866002512,
  "replayed": false,
  "payload": {
    "stream_id": 0,
    "frame_id": 8820,
    "width": 800,
    "height": 600,
    "pixel_format": "JPEG",
    "fps": 14.8,
    "target_fps": 15,
    "frame_size_bytes": 38420,
    "jpeg_quality": 12,
    "capture_timestamp_ms": 1765866002495
  }
}
```

---

### 4.7 通用指令应答包 (`0x80` / `CMD_ACK`)

所有设置 `flags.bit0 (ACK_REQ)` 的下行控制帧（如 `0x84` 总线指令、`0x85` 喇叭控制），目标节点或网关在执行完成后须返回 `0x80` 应答包。

- **二进制载荷（固定 8 字节）**：

| 偏移 | 字段名 | 类型 | 说明 |
| :--- | :--- | :--- | :--- |
| `0..1` | `ack_seq` | `uint16` LE | 对应下行指令帧的 `seq` |
| `2` | `ack_msg_type` | `uint8` | 对应下行指令帧的 `msg_type` |
| `3` | `result_code` | `uint8` | `0=OK`, `1=INVALID_PARAM`, `2=BUSY`, `3=BUS_TIMEOUT`, `4=CRC_ERROR`, `5=NODE_OFFLINE`, `255=INTERNAL_ERR` |
| `4..7` | `exec_latency_ms` | `uint32` LE | 指令执行耗时（ms） |

---

## 5. 可靠性与断网续传机制约定

1. **南向断线重连**：ESP32-S3 节点使用指数退避重连网关 TCP；STM32 串口链路通过帧同步头 `0xAA 0x55` + CRC16 状态机自动从任意字节偏移恢复同步。
2. **网关本地缓冲与 SQLite 断网续传**：
   - 高频实时流（MPU6050 姿态、摄像头帧）优先进入内存环形缓冲（`internal/storage/ringbuf`），消费慢时丢旧保新，保证实时性。
   - 关键事件流（告警包、工业总线帧、节点状态变化、控制审计）在北向上位机离线时自动持久化至 SQLite WAL 队列（`internal/storage/sqlite`）；上位机重连后按 `gateway_rx_ms` 顺序补发，并将信封字段 `replayed` 置为 `true`（二进制 `flags.bit1 = 1`）。
3. **版本演进**：协议大版本变更通过帧头 `version` 区分；次版本新增字段时，二进制载荷优先利用 `reserved` 字节，JSON / Protobuf 保持向前兼容（忽略未知字段）。
