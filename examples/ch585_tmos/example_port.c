/* Minimal integration shape. Replace the APP_* calls with project functions. */
#include "ec800m_mqtt.h"

extern uint32_t APP_NowMilliseconds(void);
extern bool APP_ModemUartWrite(const uint8_t *data, size_t length);
extern void APP_ModemPower(bool enabled);
extern void APP_Log(const char *text);

static uint32_t PortNow(void *user)
{
    (void)user;
    return APP_NowMilliseconds();
}

static bool PortWrite(void *user, const uint8_t *data, size_t length)
{
    (void)user;
    return APP_ModemUartWrite(data, length);
}

static void PortPower(void *user, bool enabled)
{
    (void)user;
    APP_ModemPower(enabled);
}

static void PortEvent(void *user, Ec800mMqttEvent event, int detail)
{
    (void)user;
    (void)event;
    (void)detail;
}

static void PortMessage(void *user, const char *topic, const uint8_t *payload, size_t length)
{
    (void)user;
    (void)topic;
    (void)payload;
    (void)length;
}

static void PortLog(void *user, Ec800mMqttLogLevel level, const char *text)
{
    (void)user;
    (void)level;
    APP_Log(text);
}

static Ec800mMqtt mqtt;

bool ExampleMqttInit(void)
{
    static const Ec800mMqttConfig config = {.host = "mqtt.example.com",
                                            .port = 1883U,
                                            .client_id = "replace-with-device-id",
                                            .username = "",
                                            .password = "",
                                            .apn = "",
                                            .subscribe_topic = "/device/down",
                                            .keep_alive_seconds = 120U,
                                            .startup_delay_ms = 5000U,
                                            .retry_delay_ms = 10000U,
                                            .subscribe_qos = 1U,
                                            .clean_session = true};
    static const Ec800mMqttPort port = {.user = NULL,
                                        .now_ms = PortNow,
                                        .uart_write = PortWrite,
                                        .power_set = PortPower,
                                        .on_event = PortEvent,
                                        .on_message = PortMessage,
                                        .log = PortLog};

    if (!Ec800mMqtt_Init(&mqtt, &config, &port))
        return false;
    Ec800mMqtt_Start(&mqtt);
    return true;
}

void ExampleMqttPoll(void)
{
    Ec800mMqtt_Process(&mqtt);
}

void ExampleMqttUartRx(const uint8_t *data, size_t length)
{
    Ec800mMqtt_FeedRx(&mqtt, data, length);
}
