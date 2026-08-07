#include "ec800m_mqtt.h"
#include "ec800m_mqtt_parser.h"

#include <stdio.h>
#include <string.h>

enum
{
    STEP_STOPPED = 0,
    STEP_BOOT_WAIT,
    STEP_AT,
    STEP_ECHO_OFF,
    STEP_VERBOSE_ERRORS,
    STEP_IMEI,
    STEP_ICCID,
    STEP_SIM,
    STEP_REGISTRATION,
    STEP_SIGNAL,
    STEP_APN,
    STEP_ATTACH,
    STEP_ACTIVATE,
    STEP_MQTT_VERSION,
    STEP_MQTT_PDP,
    STEP_MQTT_KEEPALIVE,
    STEP_MQTT_SESSION,
    STEP_MQTT_RECEIVE_MODE,
    STEP_MQTT_OPEN_COMMAND,
    STEP_MQTT_OPEN_RESULT,
    STEP_MQTT_CONNECT_COMMAND,
    STEP_MQTT_CONNECT_RESULT,
    STEP_MQTT_SUBSCRIBE_COMMAND,
    STEP_MQTT_SUBSCRIBE_RESULT,
    STEP_ONLINE,
    STEP_BACKOFF
};

/* The state machine owns one command at a time. QMT commands additionally
 * wait for their asynchronous URC after the immediate AT final result. */
#define COMMAND_TIMEOUT_MS 5000U
#define OPEN_TIMEOUT_MS 120000U
#define CONNECT_TIMEOUT_MS 30000U

static uint32_t Now(Ec800mMqtt *mqtt)
{
    return mqtt->port.now_ms(mqtt->port.user);
}

static bool TimeReached(uint32_t now, uint32_t deadline)
{
    /* Signed subtraction keeps comparisons valid across uint32_t wraparound. */
    return (int32_t)(now - deadline) >= 0;
}

static void Log(Ec800mMqtt *mqtt, Ec800mMqttLogLevel level, const char *text)
{
    if (mqtt->port.log != NULL)
        mqtt->port.log(mqtt->port.user, level, text);
}

static void Event(Ec800mMqtt *mqtt, Ec800mMqttEvent event, int detail)
{
    if (mqtt->port.on_event != NULL)
        mqtt->port.on_event(mqtt->port.user, event, detail);
}

static bool SafeText(const char *text, bool allow_empty)
{
    /* All configuration strings are inserted into quoted AT arguments. */
    if (text == NULL)
        return allow_empty;
    if (!allow_empty && (*text == '\0'))
        return false;
    while (*text != '\0')
    {
        if ((*text == '"') || (*text == '\r') || (*text == '\n'))
            return false;
        text++;
    }
    return true;
}

static void SetState(Ec800mMqtt *mqtt, Ec800mMqttState state)
{
    mqtt->public_state = state;
}

static void Backoff(Ec800mMqtt *mqtt, int detail)
{
    mqtt->command_waiting = false;
    mqtt->publish_wait_prompt = false;
    mqtt->publish_wait_result = false;
    mqtt->step = STEP_BACKOFF;
    mqtt->deadline_ms = Now(mqtt) + mqtt->config.retry_delay_ms;
    SetState(mqtt, EC800M_MQTT_STATE_BACKOFF);
    Event(mqtt, EC800M_MQTT_EVENT_ERROR, detail);
}

static bool Write(Ec800mMqtt *mqtt, const void *data, size_t length)
{
    return mqtt->port.uart_write(mqtt->port.user, (const uint8_t *)data, length);
}

static bool Command(Ec800mMqtt *mqtt, const char *command, uint32_t timeout)
{
    char text[320];
    int length = snprintf(text, sizeof(text), "%s\r\n", command);
    if ((length <= 0) || ((size_t)length >= sizeof(text)) || !Write(mqtt, text, (size_t)length))
        return false;
    mqtt->command_waiting = true;
    mqtt->command_ok = false;
    mqtt->deadline_ms = Now(mqtt) + timeout;
    return true;
}

static void NextAfterCommand(Ec800mMqtt *mqtt, bool success)
{
    mqtt->command_waiting = false;
    if (!success)
    {
        if (mqtt->step == STEP_REGISTRATION)
        {
            mqtt->step = STEP_BACKOFF;
            mqtt->deadline_ms = Now(mqtt) + mqtt->config.retry_delay_ms;
            SetState(mqtt, EC800M_MQTT_STATE_REGISTERING);
            return;
        }
        Backoff(mqtt, mqtt->step);
        return;
    }

    switch (mqtt->step)
    {
    case STEP_AT:
        mqtt->step = STEP_ECHO_OFF;
        break;
    case STEP_ECHO_OFF:
        mqtt->step = STEP_VERBOSE_ERRORS;
        break;
    case STEP_VERBOSE_ERRORS:
        mqtt->step = STEP_IMEI;
        break;
    case STEP_IMEI:
        mqtt->step = STEP_ICCID;
        break;
    case STEP_ICCID:
        mqtt->step = STEP_SIM;
        break;
    case STEP_SIM:
        mqtt->step = STEP_REGISTRATION;
        SetState(mqtt, EC800M_MQTT_STATE_REGISTERING);
        Event(mqtt, EC800M_MQTT_EVENT_SIM_READY, 0);
        break;
    case STEP_REGISTRATION:
        if (mqtt->registered_network)
        {
            mqtt->step = STEP_SIGNAL;
            Event(mqtt, EC800M_MQTT_EVENT_NETWORK_READY, mqtt->registration_stat);
        }
        else
        {
            mqtt->step = STEP_BACKOFF;
            mqtt->deadline_ms = Now(mqtt) + mqtt->config.retry_delay_ms;
        }
        break;
    case STEP_SIGNAL:
        mqtt->step =
            (mqtt->config.apn != NULL && mqtt->config.apn[0] != '\0') ? STEP_APN : STEP_ATTACH;
        break;
    case STEP_APN:
        mqtt->step = STEP_ATTACH;
        break;
    case STEP_ATTACH:
        mqtt->step = STEP_ACTIVATE;
        break;
    case STEP_ACTIVATE:
        mqtt->step = STEP_MQTT_VERSION;
        SetState(mqtt, EC800M_MQTT_STATE_CONNECTING);
        break;
    case STEP_MQTT_VERSION:
        mqtt->step = STEP_MQTT_PDP;
        break;
    case STEP_MQTT_PDP:
        mqtt->step = STEP_MQTT_KEEPALIVE;
        break;
    case STEP_MQTT_KEEPALIVE:
        mqtt->step = STEP_MQTT_SESSION;
        break;
    case STEP_MQTT_SESSION:
        mqtt->step = STEP_MQTT_RECEIVE_MODE;
        break;
    case STEP_MQTT_RECEIVE_MODE:
        mqtt->step = STEP_MQTT_OPEN_COMMAND;
        break;
    case STEP_MQTT_OPEN_COMMAND:
        mqtt->step = STEP_MQTT_OPEN_RESULT;
        mqtt->deadline_ms = Now(mqtt) + OPEN_TIMEOUT_MS;
        break;
    case STEP_MQTT_CONNECT_COMMAND:
        mqtt->step = STEP_MQTT_CONNECT_RESULT;
        mqtt->deadline_ms = Now(mqtt) + CONNECT_TIMEOUT_MS;
        break;
    case STEP_MQTT_SUBSCRIBE_COMMAND:
        mqtt->step = STEP_MQTT_SUBSCRIBE_RESULT;
        mqtt->deadline_ms = Now(mqtt) + CONNECT_TIMEOUT_MS;
        break;
    default:
        break;
    }
}

static void HandleUrc(Ec800mMqtt *mqtt, const char *line)
{
    int client;
    int id;
    int result;
    char topic[EC800M_MQTT_TOPIC_MAX];
    uint8_t payload[EC800M_MQTT_PAYLOAD_MAX];
    size_t payload_length;

    /* Registration and QMT result lines may arrive independently from OK. */
    if (Ec800mParser_Cereg(line, &mqtt->registration_stat))
    {
        mqtt->registered_network =
            (mqtt->registration_stat == 1U) || (mqtt->registration_stat == 5U);
    }
    if (Ec800mParser_QmtResult(line, "QMTOPEN", &client, &id, &result) &&
        (mqtt->step == STEP_MQTT_OPEN_RESULT))
    {
        if ((client == 0) && (result == 0))
            mqtt->step = STEP_MQTT_CONNECT_COMMAND;
        else
            Backoff(mqtt, result);
        return;
    }
    if (Ec800mParser_QmtResult(line, "QMTCONN", &client, &id, &result) &&
        (mqtt->step == STEP_MQTT_CONNECT_RESULT))
    {
        if ((client == 0) && (id == 0) && (result == 0))
            mqtt->step =
                (mqtt->config.subscribe_topic != NULL && mqtt->config.subscribe_topic[0] != '\0')
                    ? STEP_MQTT_SUBSCRIBE_COMMAND
                    : STEP_ONLINE;
        else
            Backoff(mqtt, result);
        return;
    }
    if (Ec800mParser_QmtResult(line, "QMTSUB", &client, &id, &result) &&
        (mqtt->step == STEP_MQTT_SUBSCRIBE_RESULT))
    {
        if ((client == 0) && (result == 0))
            mqtt->step = STEP_ONLINE;
        else
            Backoff(mqtt, result);
        return;
    }
    if (Ec800mParser_QmtResult(line, "QMTPUBEX", &client, &id, &result) &&
        mqtt->publish_wait_result)
    {
        mqtt->publish_wait_result = false;
        mqtt->publish_queued = false;
        Event(mqtt, result == 0 ? EC800M_MQTT_EVENT_PUBLISH_OK : EC800M_MQTT_EVENT_PUBLISH_FAILED,
              result);
        return;
    }
    if ((strncmp(line, "+QMTSTAT:", 9U) == 0) || (strncmp(line, "+QMTDISC:", 9U) == 0))
    {
        Event(mqtt, EC800M_MQTT_EVENT_DISCONNECTED, 0);
        Backoff(mqtt, 0);
        return;
    }
    if (Ec800mParser_QmtRecv(line, topic, sizeof(topic), payload, sizeof(payload),
                             &payload_length) &&
        (mqtt->port.on_message != NULL))
    {
        mqtt->port.on_message(mqtt->port.user, topic, payload, payload_length);
    }
}

static void HandleLine(Ec800mMqtt *mqtt, const char *line)
{
    bool success;

    if (*line == '\0')
        return;
    HandleUrc(mqtt, line);
    if (mqtt->command_waiting && Ec800mParser_Final(line, &success))
        NextAfterCommand(mqtt, success);
}

bool Ec800mMqtt_Init(Ec800mMqtt *mqtt, const Ec800mMqttConfig *config, const Ec800mMqttPort *port)
{
    if ((mqtt == NULL) || (config == NULL) || (port == NULL) || (port->now_ms == NULL) ||
        (port->uart_write == NULL) || !SafeText(config->host, false) ||
        !SafeText(config->client_id, false) || !SafeText(config->username, true) ||
        !SafeText(config->password, true) || !SafeText(config->apn, true) ||
        !SafeText(config->subscribe_topic, true) || (config->port == 0U) ||
        (config->subscribe_qos > 2U))
        return false;
    memset(mqtt, 0, sizeof(*mqtt));
    mqtt->config = *config;
    mqtt->port = *port;
    mqtt->public_state = EC800M_MQTT_STATE_STOPPED;
    mqtt->next_message_id = 1U;
    return true;
}

void Ec800mMqtt_Start(Ec800mMqtt *mqtt)
{
    if ((mqtt == NULL) || mqtt->running)
        return;
    mqtt->running = true;
    mqtt->step = STEP_BOOT_WAIT;
    mqtt->deadline_ms = Now(mqtt) + mqtt->config.startup_delay_ms;
    SetState(mqtt, EC800M_MQTT_STATE_STARTING);
    if (mqtt->port.power_set != NULL)
        mqtt->port.power_set(mqtt->port.user, true);
    Event(mqtt, EC800M_MQTT_EVENT_STARTED, 0);
}

void Ec800mMqtt_Stop(Ec800mMqtt *mqtt)
{
    if (mqtt == NULL)
        return;
    mqtt->running = false;
    mqtt->step = STEP_STOPPED;
    mqtt->command_waiting = false;
    mqtt->publish_queued = false;
    SetState(mqtt, EC800M_MQTT_STATE_STOPPED);
    if (mqtt->port.power_set != NULL)
        mqtt->port.power_set(mqtt->port.user, false);
}

void Ec800mMqtt_FeedRx(Ec800mMqtt *mqtt, const uint8_t *data, size_t length)
{
    size_t i;

    if ((mqtt == NULL) || (data == NULL))
        return;
    for (i = 0U; i < length; i++)
    {
        uint8_t byte = data[i];
        /* QMTPUBEX uses a raw '>' prompt rather than a CRLF-terminated line. */
        if (mqtt->publish_wait_prompt && (byte == '>'))
        {
            mqtt->publish_wait_prompt = false;
            if (!Write(mqtt, mqtt->publish_payload, mqtt->publish_length))
            {
                mqtt->publish_queued = false;
                Event(mqtt, EC800M_MQTT_EVENT_PUBLISH_FAILED, -1);
            }
            else
            {
                mqtt->publish_wait_result = true;
                mqtt->deadline_ms = Now(mqtt) + CONNECT_TIMEOUT_MS;
            }
            continue;
        }
        if (byte == '\r')
            continue;
        if (byte == '\n')
        {
            mqtt->line[mqtt->line_length] = '\0';
            HandleLine(mqtt, mqtt->line);
            mqtt->line_length = 0U;
            continue;
        }
        if ((mqtt->line_length + 1U) < sizeof(mqtt->line))
            mqtt->line[mqtt->line_length++] = (char)byte;
        else
        {
            mqtt->line_length = 0U;
            Log(mqtt, EC800M_MQTT_LOG_ERROR, "EC800M RX line overflow");
        }
    }
}

static bool SendPublish(Ec800mMqtt *mqtt)
{
    char command[256];
    int length;

    mqtt->publish_message_id = mqtt->next_message_id++;
    if (mqtt->next_message_id == 0U)
        mqtt->next_message_id = 1U;
    length = snprintf(command, sizeof(command), "AT+QMTPUBEX=0,%u,%u,%u,\"%s\",%u\r\n",
                      mqtt->publish_message_id, mqtt->publish_qos, mqtt->publish_retain ? 1U : 0U,
                      mqtt->publish_topic, (unsigned)mqtt->publish_length);
    if ((length <= 0) || ((size_t)length >= sizeof(command)) ||
        !Write(mqtt, command, (size_t)length))
        return false;
    mqtt->publish_wait_prompt = true;
    mqtt->deadline_ms = Now(mqtt) + COMMAND_TIMEOUT_MS;
    return true;
}

void Ec800mMqtt_Process(Ec800mMqtt *mqtt)
{
    char command[320];
    uint32_t now;

    if ((mqtt == NULL) || !mqtt->running)
        return;
    now = Now(mqtt);
    if ((mqtt->command_waiting || mqtt->publish_wait_prompt || mqtt->publish_wait_result) &&
        TimeReached(now, mqtt->deadline_ms))
    {
        if (mqtt->publish_wait_prompt || mqtt->publish_wait_result)
        {
            mqtt->publish_wait_prompt = false;
            mqtt->publish_wait_result = false;
            mqtt->publish_queued = false;
            Event(mqtt, EC800M_MQTT_EVENT_PUBLISH_FAILED, -2);
        }
        else
            Backoff(mqtt, -2);
        return;
    }
    if (mqtt->command_waiting)
        return;

    switch (mqtt->step)
    {
    case STEP_BOOT_WAIT:
        if (TimeReached(now, mqtt->deadline_ms))
        {
            mqtt->step = STEP_AT;
            (void)Command(mqtt, "AT", COMMAND_TIMEOUT_MS);
        }
        break;
    case STEP_AT:
        (void)Command(mqtt, "AT", COMMAND_TIMEOUT_MS);
        break;
    case STEP_ECHO_OFF:
        (void)Command(mqtt, "ATE0", COMMAND_TIMEOUT_MS);
        break;
    case STEP_VERBOSE_ERRORS:
        (void)Command(mqtt, "AT+CMEE=2", COMMAND_TIMEOUT_MS);
        break;
    case STEP_IMEI:
        (void)Command(mqtt, "AT+CGSN", COMMAND_TIMEOUT_MS);
        break;
    case STEP_ICCID:
        (void)Command(mqtt, "AT+QCCID", COMMAND_TIMEOUT_MS);
        break;
    case STEP_SIM:
        (void)Command(mqtt, "AT+CPIN?", COMMAND_TIMEOUT_MS);
        break;
    case STEP_REGISTRATION:
        mqtt->registered_network = false;
        (void)Command(mqtt, "AT+CEREG?", COMMAND_TIMEOUT_MS);
        break;
    case STEP_SIGNAL:
        (void)Command(mqtt, "AT+CSQ", COMMAND_TIMEOUT_MS);
        break;
    case STEP_APN:
        (void)snprintf(command, sizeof(command), "AT+CGDCONT=1,\"IP\",\"%s\"", mqtt->config.apn);
        (void)Command(mqtt, command, COMMAND_TIMEOUT_MS);
        break;
    case STEP_ATTACH:
        (void)Command(mqtt, "AT+CGATT=1", CONNECT_TIMEOUT_MS);
        break;
    case STEP_ACTIVATE:
        (void)Command(mqtt, "AT+CGACT=1,1", CONNECT_TIMEOUT_MS);
        break;
    case STEP_MQTT_VERSION:
        (void)Command(mqtt, "AT+QMTCFG=\"version\",0,4", COMMAND_TIMEOUT_MS);
        break;
    case STEP_MQTT_PDP:
        (void)Command(mqtt, "AT+QMTCFG=\"pdpcid\",0,1", COMMAND_TIMEOUT_MS);
        break;
    case STEP_MQTT_KEEPALIVE:
        (void)snprintf(command, sizeof(command), "AT+QMTCFG=\"keepalive\",0,%u",
                       mqtt->config.keep_alive_seconds);
        (void)Command(mqtt, command, COMMAND_TIMEOUT_MS);
        break;
    case STEP_MQTT_SESSION:
        (void)snprintf(command, sizeof(command), "AT+QMTCFG=\"session\",0,%u",
                       mqtt->config.clean_session ? 1U : 0U);
        (void)Command(mqtt, command, COMMAND_TIMEOUT_MS);
        break;
    case STEP_MQTT_RECEIVE_MODE:
        (void)Command(mqtt, "AT+QMTCFG=\"recv/mode\",0,0,1", COMMAND_TIMEOUT_MS);
        break;
    case STEP_MQTT_OPEN_COMMAND:
        (void)snprintf(command, sizeof(command), "AT+QMTOPEN=0,\"%s\",%u", mqtt->config.host,
                       mqtt->config.port);
        (void)Command(mqtt, command, COMMAND_TIMEOUT_MS);
        break;
    case STEP_MQTT_CONNECT_COMMAND:
        (void)snprintf(command, sizeof(command), "AT+QMTCONN=0,\"%s\",\"%s\",\"%s\"",
                       mqtt->config.client_id,
                       mqtt->config.username != NULL ? mqtt->config.username : "",
                       mqtt->config.password != NULL ? mqtt->config.password : "");
        (void)Command(mqtt, command, COMMAND_TIMEOUT_MS);
        break;
    case STEP_MQTT_SUBSCRIBE_COMMAND:
        (void)snprintf(command, sizeof(command), "AT+QMTSUB=0,1,\"%s\",%u",
                       mqtt->config.subscribe_topic, mqtt->config.subscribe_qos);
        (void)Command(mqtt, command, COMMAND_TIMEOUT_MS);
        break;
    case STEP_MQTT_OPEN_RESULT:
    case STEP_MQTT_CONNECT_RESULT:
    case STEP_MQTT_SUBSCRIBE_RESULT:
        if (TimeReached(now, mqtt->deadline_ms))
            Backoff(mqtt, -3);
        break;
    case STEP_ONLINE:
        if (mqtt->public_state != EC800M_MQTT_STATE_ONLINE)
        {
            SetState(mqtt, EC800M_MQTT_STATE_ONLINE);
            Event(mqtt, EC800M_MQTT_EVENT_CONNECTED, 0);
        }
        if (mqtt->publish_queued && !mqtt->publish_wait_prompt && !mqtt->publish_wait_result &&
            !SendPublish(mqtt))
        {
            mqtt->publish_queued = false;
            Event(mqtt, EC800M_MQTT_EVENT_PUBLISH_FAILED, -1);
        }
        break;
    case STEP_BACKOFF:
        if (TimeReached(now, mqtt->deadline_ms))
        {
            mqtt->step = mqtt->registered_network ? STEP_MQTT_OPEN_COMMAND : STEP_REGISTRATION;
            SetState(mqtt, mqtt->registered_network ? EC800M_MQTT_STATE_CONNECTING
                                                    : EC800M_MQTT_STATE_REGISTERING);
        }
        break;
    default:
        break;
    }
}

bool Ec800mMqtt_Publish(Ec800mMqtt *mqtt, const char *topic, const uint8_t *payload, size_t length,
                        uint8_t qos, bool retain)
{
    size_t topic_length;
    if ((mqtt == NULL) || (topic == NULL) || (payload == NULL) ||
        (mqtt->public_state != EC800M_MQTT_STATE_ONLINE) || mqtt->publish_queued ||
        (length > sizeof(mqtt->publish_payload)) || (qos > 2U) || !SafeText(topic, false))
        return false;
    topic_length = strlen(topic);
    if (topic_length >= sizeof(mqtt->publish_topic))
        return false;
    memcpy(mqtt->publish_topic, topic, topic_length + 1U);
    memcpy(mqtt->publish_payload, payload, length);
    mqtt->publish_length = length;
    mqtt->publish_qos = qos;
    mqtt->publish_retain = retain;
    mqtt->publish_queued = true;
    return true;
}

Ec800mMqttState Ec800mMqtt_GetState(const Ec800mMqtt *mqtt)
{
    return mqtt != NULL ? mqtt->public_state : EC800M_MQTT_STATE_STOPPED;
}

const char *Ec800mMqtt_StateName(Ec800mMqttState state)
{
    switch (state)
    {
    case EC800M_MQTT_STATE_STOPPED:
        return "STOPPED";
    case EC800M_MQTT_STATE_STARTING:
        return "STARTING";
    case EC800M_MQTT_STATE_REGISTERING:
        return "REGISTERING";
    case EC800M_MQTT_STATE_CONNECTING:
        return "CONNECTING";
    case EC800M_MQTT_STATE_ONLINE:
        return "ONLINE";
    case EC800M_MQTT_STATE_BACKOFF:
        return "BACKOFF";
    default:
        return "UNKNOWN";
    }
}
