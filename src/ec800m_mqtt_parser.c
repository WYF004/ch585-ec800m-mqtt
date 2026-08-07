#include "ec800m_mqtt_parser.h"
#include "ec800m_mqtt.h"

#include <stdio.h>
#include <string.h>

bool Ec800mParser_Final(const char *line, bool *success)
{
    if ((line == NULL) || (success == NULL))
        return false;
    if (strcmp(line, "OK") == 0)
    {
        *success = true;
        return true;
    }
    if ((strcmp(line, "ERROR") == 0) || (strncmp(line, "+CME ERROR:", 11U) == 0) ||
        (strncmp(line, "+CMS ERROR:", 11U) == 0))
    {
        *success = false;
        return true;
    }
    return false;
}

bool Ec800mParser_Cereg(const char *line, uint8_t *status)
{
    const char *p;
    int first;
    int second;
    int count;

    if ((line == NULL) || (status == NULL))
        return false;
    p = strstr(line, "+CEREG:");
    if (p == NULL)
        return false;
    first = 0;
    second = 0;
    count = sscanf(p, "+CEREG: %d,%d", &first, &second);
    if (count == 2)
        first = second;
    else if (count != 1)
        return false;
    if ((first < 0) || (first > 255))
        return false;
    *status = (uint8_t)first;
    return true;
}

bool Ec800mParser_QmtResult(const char *line, const char *name, int *client, int *id, int *result)
{
    char prefix[24];
    int parsed;

    if ((line == NULL) || (name == NULL) || (client == NULL) || (id == NULL) || (result == NULL))
        return false;
    if (snprintf(prefix, sizeof(prefix), "+%s:", name) <= 0)
        return false;
    if (strncmp(line, prefix, strlen(prefix)) != 0)
        return false;
    *client = -1;
    *id = -1;
    *result = -1;
    parsed = sscanf(line + strlen(prefix), " %d,%d,%d", client, id, result);
    if (parsed == 3)
        return true;
    parsed = sscanf(line + strlen(prefix), " %d,%d", client, result);
    if (parsed == 2)
    {
        *id = -1;
        return true;
    }
    return false;
}

static bool CopyQuoted(const char **cursor, char *output, size_t capacity)
{
    const char *p = *cursor;
    size_t length = 0U;

    while ((*p == ' ') || (*p == ','))
        p++;
    if (*p++ != '"')
        return false;
    while ((*p != '\0') && (*p != '"'))
    {
        char value = *p++;
        if ((value == '\\') && (*p != '\0'))
        {
            value = *p++;
            if (value == 'n')
                value = '\n';
            else if (value == 'r')
                value = '\r';
            else if (value == 't')
                value = '\t';
        }
        if ((length + 1U) >= capacity)
            return false;
        output[length++] = value;
    }
    if (*p++ != '"')
        return false;
    output[length] = '\0';
    *cursor = p;
    return true;
}

bool Ec800mParser_QmtRecv(const char *line, char *topic, size_t topic_size, uint8_t *payload,
                          size_t payload_size, size_t *payload_length)
{
    const char *p;
    char text[EC800M_MQTT_LINE_MAX];
    int client;
    int id;
    size_t length;

    if ((line == NULL) || (topic == NULL) || (topic_size == 0U) || (payload == NULL) ||
        (payload_length == NULL))
        return false;
    p = strstr(line, "+QMTRECV:");
    if (p == NULL)
        return false;
    p += 9U;
    if (sscanf(p, " %d,%d", &client, &id) != 2)
        return false;
    (void)client;
    (void)id;
    p = strchr(p, ',');
    if (p == NULL)
        return false;
    p = strchr(p + 1, ',');
    if (p == NULL)
        return false;
    if (!CopyQuoted(&p, topic, topic_size))
        return false;
    if (!CopyQuoted(&p, text, sizeof(text)))
        return false;
    length = strlen(text);
    if (length > payload_size)
        return false;
    memcpy(payload, text, length);
    *payload_length = length;
    return true;
}
