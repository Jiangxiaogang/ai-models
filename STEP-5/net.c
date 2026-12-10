#include "net.h"

#include <windows.h>
#include <limits.h>
#include <stdio.h>

int socket_send_all(SOCKET client, const char *data, size_t length) {
    const char *cursor = data;

    while (length > 0) {
        int chunk = length > (size_t)INT_MAX ? INT_MAX : (int)length;
        int sent = send(client, cursor, chunk, 0);

        if (sent == SOCKET_ERROR || sent == 0) {
            return 0;
        }

        cursor += sent;
        length -= (size_t)sent;
    }

    return 1;
}

void http_date(char *buffer, size_t size) {
    static const char *days[] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };
    static const char *months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    SYSTEMTIME time;

    GetSystemTime(&time);
    snprintf(buffer, size, "%s, %02u %s %04u %02u:%02u:%02u GMT",
        days[time.wDayOfWeek],
        (unsigned int)time.wDay,
        months[time.wMonth - 1],
        (unsigned int)time.wYear,
        (unsigned int)time.wHour,
        (unsigned int)time.wMinute,
        (unsigned int)time.wSecond);
}
