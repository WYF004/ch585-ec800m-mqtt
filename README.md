# CH585 EC800M MQTT

一个无动态内存、非阻塞的 EC800M MQTT C 模块，适合 CH585 + TMOS 项目，也可以移植到其他裸机或 RTOS 工程。

The transport core is platform-independent C99. All hardware access is
provided by callbacks, so the same state machine can be reused outside CH585.

## 当前范围

- EC800M 上电后的 AT 同步、SIM 检查、注网和 PDP 激活。
- 读取 IMEI (`AT+CGSN`) 与 ICCID (`AT+QCCID`) 的启动流程。
- 使用移远 `QMT*` 命令连接、订阅和发布 MQTT。
- UART 字节流和常用 MQTT URC 解析。
- 单条发布队列，支持 QoS 0/1/2。
- 回调式平台适配，不依赖 TMOS、FreeRTOS 或特定 UART 驱动。
- 不包含任何服务器地址、客户账号、密码、签名密钥或业务协议。
- 公共接口带有 Doxygen 风格说明，核心源码保持单一职责和零动态分配。

## 目录

```text
include/                 公共 API
src/                     EC800M 状态机和解析器
examples/ch585_tmos/     CH585/TMOS 接入示例
tests/                   主机解析测试
```

## 接入方法

1. 将 `src/ec800m_mqtt.c`、`src/ec800m_mqtt_parser.c` 加入工程。
2. 添加头文件搜索路径 `include` 和 `src`。
3. 实现 `Ec800mMqttPort` 中的毫秒时钟、UART发送、模组供电和事件回调。
4. UART收到数据时调用 `Ec800mMqtt_FeedRx()`。
5. 在 TMOS 任务或主循环中持续调用 `Ec800mMqtt_Process()`。

完整接线形式参考 `examples/ch585_tmos/example_port.c`。

## 安全约束

- MQTT账号和密码由调用方提供，库不会记录密码。
- Host、Client ID、用户名、密码、APN和Topic禁止包含引号或换行，避免AT命令注入。
- 示例值均为占位符，仓库不得提交生产密钥。
- TLS和证书校验尚未加入；生产环境不要把1883明文MQTT暴露到公网。

## 已知限制

- 当前版本只有一条发布队列；上一条发布完成后才能提交下一条。
- 下行使用 EC800M 直接接收模式，适合文本/JSON；二进制或超长下行应扩展为缓存读取模式。
- 模块只负责网络和MQTT传输，不负责客户平台签名或业务字段。

## 构建测试

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## 说明

本仓库仅提供通用 EC800M MQTT 传输层。客户平台的 LOGIN、HEART、REPORT、ALARM、EXECCMD、UPGRADE 等业务协议应放在独立的上层模块中，通过 `Publish` 和 `on_message` 使用本库。

发布许可证将在仓库公开属性确定后补充。
