# 多协议工业边缘遥测网关与上位机系统

面向多源异构工业感知场景的三层分布式遥测与控制 Monorepo 工程：**边缘感知层（ESP32-S3 / STM32F103C8T6）→ Go 汇聚网关层 → Windows C++17 Qt6 Widgets 上位机层**。

---

## 1. 系统拓扑与硬件分工

```text
+-------------------------------------------------------------------+
|                     边缘感知层 (firmware/)                         |
|                                                                   |
|  [节点 A: 视觉节点]      [节点 B: 环境与声学]     [节点 C: 工业总线] |
|  ESP32-S3 + GC2640       ESP32-S3               STM32F103C8T6     |
|  - 图像/MJPEG 视频流     - RCWL-1605 超声波      - RS-485 Modbus  |
|  - 帧元数据遥测          - MPU6050 六轴姿态      - TJA1050 CAN    |
|                          - INMP441 麦克风                          |
|                          - MAX98357A 喇叭功放                      |
+------------+---------------------+--------------------+-----------+
             | Wi-Fi TCP 流        | Wi-Fi TCP / UART   | UART/USB-CDC
             v                     v                    v
+-------------------------------------------------------------------+
|                       Go 汇聚网关层 (gateway/)                     |
|  南向采集: serial / modbus / can / tcpstream                      |
|  核心总线: core/bus (事件路由) + core/registry (心跳与在线状态)     |
|  可靠缓存: storage/ringbuf (环形缓冲) + storage/sqlite (断网续传)   |
|  北向服务: northbound/tcp (4B长度前缀JSON) + northbound/grpc       |
+---------------------------------+---------------------------------+
                                  | TCP / gRPC (proto/v1)
                                  v
+-------------------------------------------------------------------+
|                Windows 上位机层 (host_qt/)                         |
|  C++17 + CMake + Qt6 Widgets (严格纯代码构建 UI，零 .ui，零 QML)    |
|  分层解耦: src/core | src/datasource | src/models | src/ui        |
+-------------------------------------------------------------------+
```

---

## 2. 仓库目录结构与模块职责

| 路径 | 职责说明 |
| :--- | :--- |
| `docs/` | 架构设计、硬件接线与核心通信协议规范（详见 [`docs/protocol.md`](docs/protocol.md)） |
| `proto/v1/` | 三端共享的 Protobuf / gRPC 契约定义（[`telemetry.proto`](proto/v1/telemetry.proto)） |
| `firmware/common/` | 跨 MCU 共享的 C/C++ 二进制帧结构与 CRC16 公共头文件目录 |
| `firmware/esp32_cam_node/` | **节点 A**：ESP32-S3 + GC2640 PlatformIO 工程 |
| `firmware/esp32_sensor_audio_node/` | **节点 B**：ESP32-S3 + RCWL-1605 + MPU6050 + INMP441 + MAX98357A PlatformIO 工程 |
| `firmware/stm32_bus_node/` | **节点 C**：STM32F103C8T6 + RS-485 (Modbus-RTU) + TJA1050 CAN PlatformIO 工程 |
| `gateway/` | Go 汇聚网关，南/北向解耦，内含环形缓冲与 SQLite 断网续传目录 |
| `host_qt/` | Windows C++17 + Qt6 Widgets 纯代码上位机，按 `core`/`datasource`/`models`/`ui`/`resources` 分层 |
| `scripts/` | 后续用于 Proto 代码生成、联调模拟与一键构建的辅助脚本 |

---

## 3. 各子项目构建方式（骨架阶段参考）

> 当前为 **Stage 1（项目骨架与协议契约阶段）**，尚未编写具体业务驱动与 UI 实现源码；以下为各端工具链验证与后续构建入口。

### 3.1 固件层（PlatformIO）

需安装 [PlatformIO Core CLI](https://platformio.org/) 或 VS Code PlatformIO 插件：

```powershell
# 节点 A：ESP32-S3 视觉节点
pio run -d firmware/esp32_cam_node

# 节点 B：ESP32-S3 环境与声学节点
pio run -d firmware/esp32_sensor_audio_node

# 节点 C：STM32F103C8T6 工业总线节点（ST-Link SWD 烧录）
pio run -d firmware/stm32_bus_node
```

### 3.2 汇聚网关层（Go 1.22+）

```powershell
cd gateway
go mod tidy
# Stage 2 编写 cmd/gateway/main.go 后执行：
# go build -o bin/gateway.exe ./cmd/gateway
```

### 3.3 上位机层（Windows / C++17 / CMake / Qt6 Widgets）

强制约束：`CMAKE_AUTOUIC OFF`，严格使用纯 C++ Qt6 Widgets 构建界面，禁止任何 `.ui` 文件及 QML。

```powershell
# 配置（将 CMAKE_PREFIX_PATH 替换为本机 Qt6 安装路径，例如 C:/Qt/6.7.3/msvc2022_64）
cmake -S host_qt -B host_qt/build -DCMAKE_PREFIX_PATH="C:/Qt/6.7.3/msvc2022_64"

# Stage 2 添加 src/main.cpp 及各层实现后执行编译：
cmake --build host_qt/build --config Release
```

---

## 4. 协议与设计文档索引

- 完整帧格式与数据包定义：[`docs/protocol.md`](docs/protocol.md)
- gRPC / Protobuf 接口契约：[`proto/v1/telemetry.proto`](proto/v1/telemetry.proto)
