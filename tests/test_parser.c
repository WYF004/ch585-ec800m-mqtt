#include "ec800m_mqtt_parser.h"

#include <assert.h>
#include <string.h>

int main(void)
{
    bool success = false;
    uint8_t status = 0U;
    int client;
    int id;
    int result;
    char topic[32];
    uint8_t payload[64];
    size_t payload_length = 0U;

    assert(Ec800mParser_Final("OK", &success) && success);
    assert(Ec800mParser_Final("+CME ERROR: operation not allowed", &success));
    assert(!success);
    assert(Ec800mParser_Cereg("+CEREG: 0,5", &status) && status == 5U);
    assert(Ec800mParser_QmtResult("+QMTOPEN: 0,0", "QMTOPEN", &client, &id, &result));
    assert(client == 0 && id == -1 && result == 0);
    assert(Ec800mParser_QmtResult("+QMTSUB: 0,7,0", "QMTSUB", &client, &id, &result));
    assert(client == 0 && id == 7 && result == 0);
    assert(Ec800mParser_QmtRecv("+QMTRECV: 0,3,\"/device/down\",\"{\\\"cmd\\\":1}\"", topic,
                                sizeof(topic), payload, sizeof(payload), &payload_length));
    assert(strcmp(topic, "/device/down") == 0);
    assert(payload_length == strlen("{\"cmd\":1}"));
    assert(memcmp(payload, "{\"cmd\":1}", payload_length) == 0);
    return 0;
}
