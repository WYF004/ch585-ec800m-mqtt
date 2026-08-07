#ifndef EC800M_MQTT_H
#define EC800M_MQTT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#ifndef EC800M_MQTT_LINE_MAX
#define EC800M_MQTT_LINE_MAX 1536U
#endif

#ifndef EC800M_MQTT_TOPIC_MAX
#define EC800M_MQTT_TOPIC_MAX 128U
#endif

#ifndef EC800M_MQTT_PAYLOAD_MAX
#define EC800M_MQTT_PAYLOAD_MAX 1024U
#endif

    typedef enum
    {
        EC800M_MQTT_EVENT_STARTED = 0,
        EC800M_MQTT_EVENT_SIM_READY,
        EC800M_MQTT_EVENT_NETWORK_READY,
        EC800M_MQTT_EVENT_CONNECTED,
        EC800M_MQTT_EVENT_DISCONNECTED,
        EC800M_MQTT_EVENT_PUBLISH_OK,
        EC800M_MQTT_EVENT_PUBLISH_FAILED,
        EC800M_MQTT_EVENT_ERROR
    } Ec800mMqttEvent;

    typedef enum
    {
        EC800M_MQTT_LOG_ERROR = 0,
        EC800M_MQTT_LOG_INFO,
        EC800M_MQTT_LOG_DEBUG
    } Ec800mMqttLogLevel;

    typedef enum
    {
        EC800M_MQTT_STATE_STOPPED = 0,
        EC800M_MQTT_STATE_STARTING,
        EC800M_MQTT_STATE_REGISTERING,
        EC800M_MQTT_STATE_CONNECTING,
        EC800M_MQTT_STATE_ONLINE,
        EC800M_MQTT_STATE_BACKOFF
    } Ec800mMqttState;

    typedef struct
    {
        /** MQTT broker hostname or numeric address. */
        const char *host;
        /** MQTT broker TCP port, normally 1883 for plaintext MQTT. */
        uint16_t port;
        /** Stable MQTT client identifier. */
        const char *client_id;
        /** Broker username; use an empty string when authentication is disabled. */
        const char *username;
        /** Broker password; never written to the module log callback. */
        const char *password;
        /** Cellular APN; use an empty string to keep the SIM/operator default. */
        const char *apn;
        /** Optional topic subscribed immediately after connecting. */
        const char *subscribe_topic;
        /** MQTT keep-alive interval in seconds. */
        uint16_t keep_alive_seconds;
        /** Delay between rail power-on and the first AT command. */
        uint16_t startup_delay_ms;
        /** Delay before retrying registration or MQTT setup. */
        uint16_t retry_delay_ms;
        /** QoS for the initial subscription, in the range 0..2. */
        uint8_t subscribe_qos;
        /** True to request a clean MQTT session. */
        bool clean_session;
    } Ec800mMqttConfig;

    typedef struct
    {
        /** Opaque pointer returned unchanged to every callback. */
        void *user;
        /** Monotonic millisecond clock; 32-bit wraparound is supported. */
        uint32_t (*now_ms)(void *user);
        /** Non-blocking UART transmit function. */
        bool (*uart_write)(void *user, const uint8_t *data, size_t length);
        /** Optional modem rail power control. */
        void (*power_set)(void *user, bool enabled);
        /** State and operation result notification. */
        void (*on_event)(void *user, Ec800mMqttEvent event, int detail);
        /** MQTT downlink notification; pointers remain valid only during callback. */
        void (*on_message)(void *user, const char *topic, const uint8_t *payload, size_t length);
        /** Optional diagnostic callback. Passwords are never passed to this hook. */
        void (*log)(void *user, Ec800mMqttLogLevel level, const char *text);
    } Ec800mMqttPort;

    typedef struct
    {
        Ec800mMqttConfig config;
        Ec800mMqttPort port;
        Ec800mMqttState public_state;
        uint8_t step;
        uint8_t retry_count;
        uint8_t registration_stat;
        uint16_t next_message_id;
        uint16_t publish_message_id;
        uint32_t deadline_ms;
        bool command_waiting;
        bool command_ok;
        bool registered_network;
        bool publish_queued;
        bool publish_wait_prompt;
        bool publish_wait_result;
        bool running;
        char line[EC800M_MQTT_LINE_MAX];
        size_t line_length;
        char publish_topic[EC800M_MQTT_TOPIC_MAX];
        uint8_t publish_payload[EC800M_MQTT_PAYLOAD_MAX];
        size_t publish_length;
        uint8_t publish_qos;
        bool publish_retain;
    } Ec800mMqtt;

    /**
     * Initialize a caller-owned context. Configuration strings must remain valid
     * for the lifetime of the context. No heap allocation is performed.
     */
    bool Ec800mMqtt_Init(Ec800mMqtt *mqtt, const Ec800mMqttConfig *config,
                         const Ec800mMqttPort *port);

    /** Power the modem rail and begin the non-blocking startup sequence. */
    void Ec800mMqtt_Start(Ec800mMqtt *mqtt);

    /** Stop processing, clear queued work, and turn off the modem rail. */
    void Ec800mMqtt_Stop(Ec800mMqtt *mqtt);

    /** Advance the state machine. Call frequently from the main loop or TMOS task. */
    void Ec800mMqtt_Process(Ec800mMqtt *mqtt);

    /** Feed bytes received from the modem UART into the parser. */
    void Ec800mMqtt_FeedRx(Ec800mMqtt *mqtt, const uint8_t *data, size_t length);

    /**
     * Queue one MQTT publication. Returns false when offline, busy, invalid, or
     * larger than EC800M_MQTT_PAYLOAD_MAX.
     */
    bool Ec800mMqtt_Publish(Ec800mMqtt *mqtt, const char *topic, const uint8_t *payload,
                            size_t length, uint8_t qos, bool retain);

    /** Return the externally visible connection state. */
    Ec800mMqttState Ec800mMqtt_GetState(const Ec800mMqtt *mqtt);

    /** Return a stable English name for an externally visible state. */
    const char *Ec800mMqtt_StateName(Ec800mMqttState state);

#ifdef __cplusplus
}
#endif

#endif
