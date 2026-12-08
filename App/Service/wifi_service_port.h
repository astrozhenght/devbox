#ifndef WIFI_SERVICE_PORT_H
#define WIFI_SERVICE_PORT_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "weather_service.h"

typedef struct {
    uint16_t year;
    uint8_t month, day, weekday, hour, minute, second;
} time_service_datetime_t;
typedef enum {
    WIFI_SERVICE_CMD_NONE=0, WIFI_SERVICE_CMD_CONNECT,
    WIFI_SERVICE_CMD_GET_WEATHER, WIFI_SERVICE_CMD_GET_SNTPTIME,
    WIFI_SERVICE_CMD_SCAN, WIFI_SERVICE_CMD_DISCONNECT,
    WIFI_SERVICE_CMD_CONNECT_CREDENTIALS, WIFI_SERVICE_CMD_SIGNAL,
    WIFI_SERVICE_CMD_VALIDATE_WEATHER
} wifi_service_command_t;
typedef enum {
    WIFI_SERVICE_STATUS_OK=0, WIFI_SERVICE_STATUS_ERROR,
    WIFI_SERVICE_STATUS_NO_MEMORY, WIFI_SERVICE_STATUS_WEATHER_PARSE_ERROR,
    WIFI_SERVICE_STATUS_INVALID_SNTP_TIME
} wifi_service_status_t;
#define WIFI_SERVICE_SSID_CAP 33U
#define WIFI_SERVICE_PASSWORD_CAP 65U
#define WIFI_SERVICE_MAX_NETWORKS 6U

typedef struct {
    char ssid[WIFI_SERVICE_SSID_CAP];
    int16_t rssi;
    uint8_t security;
} wifi_service_network_t;
typedef struct {
    wifi_service_network_t networks[WIFI_SERVICE_MAX_NETWORKS];
    uint8_t count;
} wifi_service_scan_result_t;
typedef struct {
    wifi_service_command_t command;
    uint32_t request_id;
    weather_endpoint_t endpoint;
    char location[48];
    char api_key[96]; /* 每个请求携带同一时刻的密钥和地区，避免修改设置时混用。 */
    char ssid[WIFI_SERVICE_SSID_CAP];
    char password[WIFI_SERVICE_PASSWORD_CAP];
} wifi_service_request_t;
typedef struct {
    wifi_service_command_t command;
    wifi_service_status_t status;
    bool is_connected;
    bool rssi_valid;
    int16_t rssi;
    char ssid[WIFI_SERVICE_SSID_CAP];
    union {
        weather_result_t weather;
        char sntp_time[26];
        wifi_service_scan_result_t scan;
    } data;
} wifi_service_message_t;
typedef struct {
    bool connected;
    bool rssi_valid;
    int16_t rssi;
    bool busy;
    wifi_service_status_t status;
    char ssid[WIFI_SERVICE_SSID_CAP];
    wifi_service_scan_result_t scan;
    uint32_t version;
} wifi_service_snapshot_t;
typedef struct {
    char firmware[128];
    uint32_t requests, received_bytes, transport_status, http_status, weather_status;
    uint32_t connected, stage;
    char connect_response[128]; /* 仅CIPSTART回复，不记录请求或凭据。 */
} wifi_service_diagnostics_t;
extern volatile wifi_service_diagnostics_t wifi_diagnostics;
#define QUEUE_SEND_MAX_DELAY (pdMS_TO_TICKS(3000))

bool time_service_parse_sntp_response(const char *response,time_service_datetime_t *time);
bool time_service_get_datetime(time_service_datetime_t *datetime);
// 区分有效 RTC 与尚未完成首次校时的默认日期。
bool time_service_is_initialized(void);
bool time_service_set_datetime(const time_service_datetime_t *datetime);
bool wifi_service_enqueue_command(uint8_t command);
bool wifi_service_enqueue_request(const wifi_service_request_t *request);
bool wifi_service_request_scan(void);
bool wifi_service_parse_rssi(const char *response, int16_t *rssi);
bool wifi_service_request_connect(const char *ssid, const char *password);
bool wifi_service_request_disconnect(void);
void wifi_service_get_snapshot(wifi_service_snapshot_t *snapshot);
const char *wifi_service_status_text(wifi_service_status_t status);
bool wifi_service_dequeue_request(wifi_service_request_t *request);
bool wifi_service_send_message(wifi_service_message_t *message);
bool wifi_service_create_command_queue(void);
bool wifi_service_create_message_queue(void);
void wifi_service_dispatch_messages(uint32_t now_ms);
/* 仅网络任务调用；返回完整HTTP正文，缓冲区由适配层持有，下次请求前有效。 */
weather_status_t wifi_service_http_get(const char *target,const char **body,size_t *length,unsigned *http_status);
#endif
