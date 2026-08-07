#ifndef EC800M_MQTT_PARSER_H
#define EC800M_MQTT_PARSER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool Ec800mParser_Final(const char *line, bool *success);
bool Ec800mParser_Cereg(const char *line, uint8_t *status);
bool Ec800mParser_QmtResult(const char *line, const char *name, int *client, int *id, int *result);
bool Ec800mParser_QmtRecv(const char *line, char *topic, size_t topic_size, uint8_t *payload,
                          size_t payload_size, size_t *payload_length);

#endif
