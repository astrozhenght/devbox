#include "wifi_task.h"
#include "FreeRTOS.h"
#include "task.h"
#include "bsp_wifi.h"
#include "config_service.h"
#include "wifi_service_port.h"
#include "weather_service_seniverse.h"
#include "weather_config.h"
#include <stdio.h>
#include <string.h>

#define WIFI_TASK_STACK_DEPTH 1280U
static TaskHandle_t wifi_task_handle;
static bool connected;
static TickType_t last_api_tick;
static bool api_sent;
static char unsolicited[160];
static char target[256] __attribute__((section(".axisram")));
static char active_ssid[WIFI_SERVICE_SSID_CAP];
static char active_password[WIFI_SERVICE_PASSWORD_CAP];
static bool auto_reconnect;
static uint32_t saved_config_version;

static bool escape_at_text(char *output, size_t capacity, const char *input)
{
    size_t n = 0;
    for (; *input; input++)
    {
        // SSID 和密码里的逗号、引号及反斜杠必须按 ESP AT 规则转义。
        bool escaped = *input == ',' || *input == '"' || *input == '\\';
        if ((uint8_t)*input < 32U || n + (escaped ? 2U : 1U) >= capacity) return false;
        if (escaped) output[n++] = '\\';
        output[n++] = *input;
    }
    output[n] = 0;
    return true;
}
static bool command(const char *text,uint16_t timeout)
{
    return bsp_wifi_execute_at_command((const uint8_t*)text,timeout)==BSP_WIFI_OK;
}
static bool connect_network(const char *ssid, const char *password)
{
    char join_command[224], escaped_ssid[65], escaped_password[129];
    if (!escape_at_text(escaped_ssid, sizeof(escaped_ssid), ssid) ||
        !escape_at_text(escaped_password, sizeof(escaped_password), password) || !ssid[0]) return false;
    wifi_diagnostics.stage=1;
    if (!command("AT\r\n",500)) {
        /* 上一版固件可能仍处于透传；先满足+++保护时间，再重新探测AT模式。 */
        vTaskDelay(pdMS_TO_TICKS(1200));
        if(bsp_wifi_exit_passthrough()!=BSP_WIFI_OK || !command("AT\r\n",1000)) return false;
    }
    (void)command("ATE0\r\n",500);
    if (command("AT+GMR\r\n",1000)) {
        const char *s=bsp_wifi_get_response();size_t n=strlen(s);
        if(n>=sizeof(wifi_diagnostics.firmware))n=sizeof(wifi_diagnostics.firmware)-1;
        memcpy((void*)wifi_diagnostics.firmware,s,n);wifi_diagnostics.firmware[n]=0;
    }
    int join_length = snprintf(join_command, sizeof(join_command),
        "AT+CWJAP=\"%s\",\"%s\"\r\n", escaped_ssid, escaped_password);
    if (join_length < 0 || join_length >= sizeof(join_command) ||
        !command("AT+CWMODE=1\r\n",1000) ||
        !command(join_command,20000) ||
        !command("AT+CIPMUX=0\r\n",500) || !command("AT+CIPMODE=0\r\n",500)) return false;
    (void)command("AT+CIPDINFO=0\r\n",500);
    /* 固件支持时设置SNI；旧固件不支持该命令仍由SSL连接本身报告结果。 */
    if (WEATHER_USE_TLS) {
        (void)command("AT+CIPSSLSIZE=4096\r\n",500); /* Non-OS AT握手缓冲；新固件可不支持。 */
        (void)command("AT+CIPSSLCSNI=\"api.seniverse.com\"\r\n",500);
    }
    wifi_diagnostics.stage=2;return true;
}
static void scan_networks(wifi_service_scan_result_t *result)
{
    const char *cursor;
    memset(result, 0, sizeof(*result));
    if (!command("AT+CWLAP\r\n", 10000)) return;
    cursor = bsp_wifi_get_response();
    while (result->count < WIFI_SERVICE_MAX_NETWORKS &&
           (cursor = strstr(cursor, "+CWLAP:(")) != NULL)
    {
        unsigned security;
        int rssi;
        char ssid[WIFI_SERVICE_SSID_CAP] = {0};
        if (sscanf(cursor, "+CWLAP:(%u,\"%32[^\"]\",%d", &security, ssid, &rssi) == 3)
        {
            bool duplicate = false;
            for (uint8_t i = 0; i < result->count; i++)
                if (strcmp(result->networks[i].ssid, ssid) == 0) duplicate = true;
            if (!duplicate)
            {
                wifi_service_network_t *network = &result->networks[result->count++];
                strcpy(network->ssid, ssid);
                network->rssi = (int16_t)rssi;
                network->security = security > UINT8_MAX ? UINT8_MAX : (uint8_t)security;
            }
        }
        cursor += 8;
    }
}
static void get_weather(const wifi_service_request_t *request,weather_result_t *result)
{
    result->request_id=request->request_id;result->endpoint=request->endpoint;
    TickType_t now=xTaskGetTickCount();
    if(api_sent && (TickType_t)(now-last_api_tick)<pdMS_TO_TICKS(WEATHER_API_INTERVAL_MS))
        vTaskDelay(pdMS_TO_TICKS(WEATHER_API_INTERVAL_MS)-(TickType_t)(now-last_api_tick));
    last_api_tick=xTaskGetTickCount();api_sent=true;
    int n=snprintf(target,sizeof(target),"/v3/weather/%s.json?key=%s&location=%s&language=zh-Hans&unit=c%s",
        request->endpoint==WEATHER_CURRENT?"now":"daily",request->api_key,request->location,
        request->endpoint==WEATHER_FORECAST?"&start=0&days=3":"");
    if(n<0 || n>=sizeof(target)){result->status=WEATHER_TOO_LARGE;return;}
    const char *body;size_t length;unsigned http_status;
    result->status=wifi_service_http_get(target,&body,&length,&http_status);
    if(result->status==WEATHER_OK) {
        result->status=weather_seniverse_parse(body,length,result);
        if(http_status!=200 && (result->status==WEATHER_OK || result->status==WEATHER_PARSE_ERROR))
            result->status=WEATHER_NETWORK_ERROR;
    }
    wifi_diagnostics.weather_status=result->status;
}
static void get_sntp(wifi_service_message_t *message)
{
    message->status=WIFI_SERVICE_STATUS_INVALID_SNTP_TIME;
    if(!command("AT+CIPSNTPCFG=1,8\r\n",500))return;
    for(unsigned i=0;i<10;i++) {
        if(command("AT+CIPSNTPTIME?\r\n",500)) {
            const char *begin=strstr(bsp_wifi_get_response(),"+CIPSNTPTIME:");
            if(begin) {
                begin+=strlen("+CIPSNTPTIME:");const char *end=strpbrk(begin,"\r\n");
                size_t n=end?(size_t)(end-begin):strlen(begin);
                if(n<sizeof(message->data.sntp_time)) {
                    char text[26];memcpy(text,begin,n);text[n]=0;
                    time_service_datetime_t dt={0};
                    if(time_service_parse_sntp_response(text,&dt) && dt.year>=2000 && dt.year<=2099) {
                        memcpy(message->data.sntp_time,text,n+1);message->status=WIFI_SERVICE_STATUS_OK;return;
                    }
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
static void read_connected_signal(wifi_service_message_t *message)
{
    message->rssi_valid = command("AT+CWJAP?\r\n", 1000) &&
        wifi_service_parse_rssi(bsp_wifi_get_response(), &message->rssi);
}

static void wifi_task_entry(void *argument)
{
    (void)argument;
    wifi_service_request_t request;wifi_service_message_t message;
    vTaskDelay(pdMS_TO_TICKS(500));
    bool receiving=bsp_wifi_start_receive()==BSP_WIFI_OK;
    TickType_t reconnect_at=0;
    TickType_t last_signal_tick=0;
    for(;;) {
        config_snapshot_t config;
        config_service_get_snapshot(&config);
        if (!config.loaded) {vTaskDelay(pdMS_TO_TICKS(20)); continue;}
        if (saved_config_version != config.version && !config.busy)
        {
            saved_config_version = config.version;
            bool configured = (config.values.flags & CONFIG_WIFI) != 0U;
            if (!configured)
            {
                bool was_connected = connected;
                if (auto_reconnect || connected) (void)command("AT+CWQAP\r\n", 2000);
                connected = false;
                auto_reconnect = false;
                active_ssid[0] = 0;
                active_password[0] = 0;
                if (was_connected)
                {
                    memset(&message, 0, sizeof(message));
                    message.command = WIFI_SERVICE_CMD_DISCONNECT;
                    message.status = WIFI_SERVICE_STATUS_OK;
                    (void)wifi_service_send_message(&message);
                }
            }
            else if (strcmp(active_ssid, config.values.ssid) || strcmp(active_password, config.values.password))
            {
                bool was_connected = connected;
                strcpy(active_ssid, config.values.ssid);
                strcpy(active_password, config.values.password);
                connected = false;
                auto_reconnect = true;
                reconnect_at = 0;
                if (was_connected)
                {
                    memset(&message, 0, sizeof(message));
                    message.command = WIFI_SERVICE_CMD_CONNECT;
                    message.status = WIFI_SERVICE_STATUS_ERROR;
                    (void)wifi_service_send_message(&message);
                }
            }
        }
        if(!wifi_service_dequeue_request(&request)) {
            if(connected) {
                size_t n,keep=strlen(unsolicited);
                bsp_wifi_status_t rx=bsp_wifi_read((uint8_t*)unsolicited+keep,sizeof(unsolicited)-keep-1U,&n);
                unsolicited[keep+n]=0;
                if(rx!=BSP_WIFI_OK || strstr(unsolicited,"WIFI DISCONNECT")) {
                    connected=false;wifi_diagnostics.connected=0;
                    memset(&message,0,sizeof(message));message.command=WIFI_SERVICE_CMD_CONNECT;
                    message.status=WIFI_SERVICE_STATUS_ERROR;(void)wifi_service_send_message(&message);
                    reconnect_at=xTaskGetTickCount()+pdMS_TO_TICKS(5000);
                }
                keep=strlen(unsolicited);
                if(keep>24)memmove(unsolicited,unsolicited+keep-24,25);
            }
            if(auto_reconnect && !connected && (int32_t)(xTaskGetTickCount()-reconnect_at)>=0) {
                receiving=receiving || bsp_wifi_start_receive()==BSP_WIFI_OK;
                connected=receiving && connect_network(active_ssid, active_password);
                unsolicited[0]=0;
                memset(&message,0,sizeof(message));message.command=WIFI_SERVICE_CMD_CONNECT;
                message.status=connected?WIFI_SERVICE_STATUS_OK:WIFI_SERVICE_STATUS_ERROR;
                message.is_connected=connected;
                if (connected) strcpy(message.ssid, active_ssid);
                if (connected) read_connected_signal(&message);
                last_signal_tick=xTaskGetTickCount();
                (void)wifi_service_send_message(&message);
                reconnect_at=xTaskGetTickCount()+pdMS_TO_TICKS(30000);
            }
            /* 查询由网络任务串行执行，开机连接和空闲期间均不依赖扫描列表。 */
            if (connected && (TickType_t)(xTaskGetTickCount()-last_signal_tick)>=pdMS_TO_TICKS(10000)) {
                memset(&message,0,sizeof(message));
                message.command=WIFI_SERVICE_CMD_SIGNAL;message.is_connected=true;
                read_connected_signal(&message);
                last_signal_tick=xTaskGetTickCount();
                (void)wifi_service_send_message(&message);
            }
            continue;
        }
        memset(&message,0,sizeof(message));message.command=request.command;
        if(request.command==WIFI_SERVICE_CMD_CONNECT) {
            auto_reconnect=active_ssid[0] != 0;
            connected=receiving && connect_network(active_ssid, active_password);
            unsolicited[0]=0;
            message.status=connected?WIFI_SERVICE_STATUS_OK:WIFI_SERVICE_STATUS_ERROR;
            reconnect_at=xTaskGetTickCount()+pdMS_TO_TICKS(30000);
        } else if(request.command==WIFI_SERVICE_CMD_CONNECT_CREDENTIALS) {
            strncpy(active_ssid, request.ssid, sizeof(active_ssid) - 1U);
            strncpy(active_password, request.password, sizeof(active_password) - 1U);
            connected=receiving && connect_network(active_ssid, active_password);
            auto_reconnect=connected;
            unsolicited[0]=0;
            message.status=connected?WIFI_SERVICE_STATUS_OK:WIFI_SERVICE_STATUS_ERROR;
            if (request.request_id)
                config_service_validation_complete(request.request_id, connected,
                    connected ? 0U : WEATHER_NETWORK_ERROR, NULL);
        } else if(request.command==WIFI_SERVICE_CMD_DISCONNECT) {
            auto_reconnect=false;
            connected=false;
            message.status=command("AT+CWQAP\r\n", 2000)?
                WIFI_SERVICE_STATUS_OK:WIFI_SERVICE_STATUS_ERROR;
        } else if(request.command==WIFI_SERVICE_CMD_SCAN) {
            scan_networks(&message.data.scan);
            message.status=message.data.scan.count > 0U?
                WIFI_SERVICE_STATUS_OK:WIFI_SERVICE_STATUS_ERROR;
        } else if(request.command==WIFI_SERVICE_CMD_VALIDATE_WEATHER) {
            get_weather(&request, &message.data.weather);
            weather_result_t *result = &message.data.weather;
            config_service_validation_complete(request.request_id, result->status == WEATHER_OK,
                result->status, result->status == WEATHER_OK ? result->data.current.city : NULL);
        } else if(request.command==WIFI_SERVICE_CMD_GET_WEATHER) {
            get_weather(&request,&message.data.weather);
            message.status=message.data.weather.status==WEATHER_OK?WIFI_SERVICE_STATUS_OK:WIFI_SERVICE_STATUS_ERROR;
            if(message.data.weather.status==WEATHER_NETWORK_ERROR) {
                /* 仅真实掉线才重连，API拒绝/SSL错误不反复重入CWJAP。 */
                if(!command("AT+CWJAP?\r\n",1000) || !strstr(bsp_wifi_get_response(),"+CWJAP:")) connected=false;
            }
        } else if(request.command==WIFI_SERVICE_CMD_GET_SNTPTIME) get_sntp(&message);
        message.is_connected=connected;
        if (connected && (request.command==WIFI_SERVICE_CMD_CONNECT ||
                          request.command==WIFI_SERVICE_CMD_CONNECT_CREDENTIALS)) {
            read_connected_signal(&message);
            last_signal_tick=xTaskGetTickCount();
        }
        if (connected) strcpy(message.ssid, active_ssid);
        wifi_diagnostics.connected=connected;
        if (request.command==WIFI_SERVICE_CMD_CONNECT_CREDENTIALS)
            memset(request.password,0,sizeof(request.password));
        memset(request.api_key, 0, sizeof(request.api_key));
        if(!wifi_service_send_message(&message)) {
            /* UI恢复后服务的60秒请求超时会结束繁忙态，不在这里死循环。 */
            wifi_diagnostics.stage=90;
        }
    }
}
bool wifi_task_create(void)
{
    return xTaskCreate(wifi_task_entry,"wifi_service",WIFI_TASK_STACK_DEPTH,NULL,2,&wifi_task_handle)==pdPASS;
}
