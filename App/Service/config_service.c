#include "config_service.h"
#include "Port/config_store.h"
#include "wifi_service_port.h"
#include "weather_service.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include <string.h>

typedef enum { JOB_LOAD, JOB_SAVE, JOB_RESET } job_kind_t;
typedef struct
{
    job_kind_t kind;
    uint32_t id;
    config_values_t values;
    char city_name[48];
} config_job_t;
static QueueHandle_t jobs;
static StaticQueue_t queue_control;
static uint8_t queue_storage[sizeof(config_job_t)] __attribute__((section(".axisram")));
static config_snapshot_t state;
static config_job_t candidate;
static uint32_t next_request;
static uint32_t validation_started;
static bool candidate_available;
static bool changing_weather;
static bool storage_loaded;

static bool ascii_token(const char *text)
{
    for (; *text; text++)
        if (!((*text >= 'a' && *text <= 'z') || (*text >= 'A' && *text <= 'Z') ||
              (*text >= '0' && *text <= '9') || *text == '-' || *text == '_' ||
              *text == '.' || *text == ':')) return false;
    return true;
}

bool config_values_valid(const config_values_t *v)
{
    if (v == NULL || (v->flags & ~(CONFIG_WIFI | CONFIG_WEATHER)) != 0U ||
        memchr(v->ssid, 0, sizeof(v->ssid)) == NULL ||
        memchr(v->password, 0, sizeof(v->password)) == NULL ||
        memchr(v->api_key, 0, sizeof(v->api_key)) == NULL ||
        memchr(v->city_id, 0, sizeof(v->city_id)) == NULL ||
        memchr(v->wallpaper.path, 0, sizeof(v->wallpaper.path)) == NULL ||
        v->wallpaper.source > 2U || v->wallpaper.fit != 0U) return false;
    const config_wallpaper_t *wallpaper = &v->wallpaper;
    if (wallpaper->source == 0U && (wallpaper->builtin_id || wallpaper->path[0])) return false;
    if (wallpaper->source == 1U && (!wallpaper->builtin_id || wallpaper->path[0])) return false;
    if (wallpaper->source == 2U && (wallpaper->builtin_id || !wallpaper->path[0])) return false;
    if ((v->flags & CONFIG_WIFI) ? !v->ssid[0] : (v->ssid[0] || v->password[0])) return false;
    for (const char *p = v->ssid; *p; p++) if ((uint8_t)*p < 32U || *p == 127) return false;
    for (const char *p = v->password; *p; p++) if ((uint8_t)*p < 32U || *p == 127) return false;
    size_t password_size = strlen(v->password);
    if (password_size && password_size < 8U) return false;
    if (password_size == 64U)
        for (unsigned i = 0; i < 64; i++)
            if (!((v->password[i] >= '0' && v->password[i] <= '9') ||
                  (v->password[i] >= 'a' && v->password[i] <= 'f') ||
                  (v->password[i] >= 'A' && v->password[i] <= 'F'))) return false;
    if (v->flags & CONFIG_WEATHER)
        return v->api_key[0] && v->city_id[0] && ascii_token(v->api_key) && ascii_token(v->city_id);
    return !v->api_key[0] && !v->city_id[0];
}

void config_service_get_snapshot(config_snapshot_t *snapshot)
{
    if (snapshot == NULL) return;
    taskENTER_CRITICAL();
    *snapshot = state;
    taskEXIT_CRITICAL();
}

bool config_service_create(void)
{
    memset(&state, 0, sizeof(state));
    storage_loaded = false;
    state.status = CONFIG_LOADING;
    jobs = xQueueCreateStatic(1, sizeof(config_job_t), queue_storage, &queue_control);
    return jobs != NULL;
}

static bool begin_candidate(const config_values_t *values, bool weather)
{
    if (!config_values_valid(values)) return false;
    taskENTER_CRITICAL();
    if (!state.loaded || state.busy || state.status == CONFIG_CORRUPT ||
        state.status == CONFIG_UNSUPPORTED || state.status == CONFIG_STORAGE_ERROR)
    {
        taskEXIT_CRITICAL();
        return false;
    }
    memset(&candidate, 0, sizeof(candidate));
    candidate.kind = JOB_SAVE;
    candidate.values = *values;
    if (++next_request == 0U) ++next_request;
    candidate.id = next_request;
    candidate_available = true;
    changing_weather = weather;
    if (!weather) memcpy(candidate.city_name, state.city_name, sizeof(candidate.city_name));
    state.request_id = candidate.id;
    state.status = CONFIG_VALIDATING;
    state.busy = true;
    state.error = 0;
    memset(state.candidate_city, 0, sizeof(state.candidate_city));
    state.version++;
    validation_started = xTaskGetTickCount();
    taskEXIT_CRITICAL();
    return true;
}

bool config_service_request_wifi(const char *ssid, const char *password)
{
    config_snapshot_t snapshot;
    wifi_service_request_t request = {0};
    if (!ssid || !password || strlen(ssid) >= sizeof(request.ssid) ||
        strlen(password) >= sizeof(request.password)) return false;
    config_service_get_snapshot(&snapshot);
    strcpy(snapshot.values.ssid, ssid);
    strcpy(snapshot.values.password, password);
    snapshot.values.flags |= CONFIG_WIFI;
    if (!begin_candidate(&snapshot.values, false)) return false;
    request.command = WIFI_SERVICE_CMD_CONNECT_CREDENTIALS;
    request.request_id = candidate.id;
    strcpy(request.ssid, ssid);
    strcpy(request.password, password);
    if (!wifi_service_enqueue_request(&request))
        config_service_validation_complete(request.request_id, false, WEATHER_NETWORK_ERROR, NULL);
    memset(request.password, 0, sizeof(request.password));
    return true;
}

bool config_service_request_weather(const char *key, const char *city_id)
{
    config_snapshot_t snapshot;
    wifi_service_request_t request = {0};
    if (!key || !city_id || strlen(key) >= sizeof(request.api_key) ||
        strlen(city_id) >= sizeof(request.location)) return false;
    config_service_get_snapshot(&snapshot);
    strcpy(snapshot.values.api_key, key);
    strcpy(snapshot.values.city_id, city_id);
    snapshot.values.flags |= CONFIG_WEATHER;
    if (!begin_candidate(&snapshot.values, true)) return false;
    request.command = WIFI_SERVICE_CMD_VALIDATE_WEATHER;
    request.endpoint = WEATHER_CURRENT;
    request.request_id = candidate.id;
    strcpy(request.api_key, key);
    strcpy(request.location, city_id);
    if (!wifi_service_enqueue_request(&request))
        config_service_validation_complete(request.request_id, false, WEATHER_NETWORK_ERROR, NULL);
    memset(request.api_key, 0, sizeof(request.api_key));
    return true;
}

void config_service_validation_complete(uint32_t id, bool success, uint32_t error, const char *city)
{
    taskENTER_CRITICAL();
    if (!candidate_available || state.status != CONFIG_VALIDATING || id != state.request_id)
    {
        taskEXIT_CRITICAL();
        return;
    }
    state.error = error;
    if (success)
    {
        if (city) strncpy(candidate.city_name, city, sizeof(candidate.city_name) - 1U);
        if (changing_weather)
        {
            // 先向用户显示服务器返回的城市，确认后才提交 EEPROM。
            memcpy(state.candidate_city, candidate.city_name, sizeof(state.candidate_city));
            state.status = CONFIG_VALIDATED;
            state.busy = false;
            state.version++;
            taskEXIT_CRITICAL();
            return;
        }
        // 状态先进入保存，队列只复制数据；不会在临界区里写 EEPROM。
        state.status = CONFIG_SAVING;
        if (xQueueSend(jobs, &candidate, 0) != pdPASS)
        {
            state.status = CONFIG_STORAGE_ERROR;
            state.busy = false;
        }
    }
    else
    {
        state.status = CONFIG_VALIDATION_ERROR;
        state.busy = false;
    }
    state.version++;
    taskEXIT_CRITICAL();
}

bool config_service_save_unverified(void)
{
    taskENTER_CRITICAL();
    if (state.busy || !candidate_available ||
        (state.status != CONFIG_VALIDATION_ERROR && state.status != CONFIG_VALIDATED))
    {
        taskEXIT_CRITICAL();
        return false;
    }
    state.busy = true;
    state.status = CONFIG_SAVING;
    state.version++;
    bool ok = xQueueSend(jobs, &candidate, 0) == pdPASS;
    if (!ok) {state.busy = false; state.status = CONFIG_STORAGE_ERROR;}
    taskEXIT_CRITICAL();
    return ok;
}

static bool submit_control(job_kind_t kind)
{
    config_job_t job = {0};
    taskENTER_CRITICAL();
    if (state.busy || !state.loaded) {taskEXIT_CRITICAL(); return false;}
    job.kind = kind;
    // 恢复网络/天气配置时保留壁纸；损坏记录只能使用已知的安全默认值。
    if (kind == JOB_RESET) job.values.wallpaper = state.values.wallpaper;
    if (++next_request == 0U) ++next_request;
    job.id = next_request;
    if (xQueueSend(jobs, &job, 0) != pdPASS) {taskEXIT_CRITICAL(); return false;}
    state.request_id = job.id;
    state.busy = true;
    state.status = kind == JOB_LOAD ? CONFIG_LOADING : CONFIG_SAVING;
    candidate_available = false;
    state.version++;
    taskEXIT_CRITICAL();
    return true;
}
bool config_service_request_reset(void) {return submit_control(JOB_RESET);}
bool config_service_request_reload(void) {return submit_control(JOB_LOAD);}

bool config_service_request_wallpaper(const config_wallpaper_t *wallpaper, uint32_t *request_id)
{
    config_job_t job = {0};
    if (wallpaper == NULL || request_id == NULL) return false;
    taskENTER_CRITICAL();
    if (!state.loaded || state.busy || candidate_available || state.status == CONFIG_CORRUPT ||
        state.status == CONFIG_UNSUPPORTED || (state.status == CONFIG_STORAGE_ERROR && !storage_loaded))
    {
        taskEXIT_CRITICAL();
        return false;
    }
    job.kind = JOB_SAVE;
    job.values = state.values;
    job.values.wallpaper = *wallpaper;
    if (!config_values_valid(&job.values)) {taskEXIT_CRITICAL(); return false;}
    memcpy(job.city_name, state.city_name, sizeof(job.city_name));
    if (++next_request == 0U) ++next_request;
    job.id = next_request;
    if (xQueueSend(jobs, &job, 0) != pdPASS) {taskEXIT_CRITICAL(); return false;}
    *request_id = job.id;
    state.request_id = job.id;
    state.busy = true;
    state.status = CONFIG_SAVING;
    state.version++;
    taskEXIT_CRITICAL();
    return true;
}

void config_service_cancel_validation(uint32_t id)
{
    taskENTER_CRITICAL();
    // 已开始事务写入则等待完成；尚在验证的候选可以安全取消。
    if (candidate_available && id == state.request_id &&
        (state.status == CONFIG_VALIDATING || state.status == CONFIG_VALIDATED ||
         state.status == CONFIG_VALIDATION_ERROR))
    {
        candidate_available = false;
        memset(&candidate, 0, sizeof(candidate));
        state.status = state.values.flags ? CONFIG_READY : CONFIG_EMPTY;
        state.busy = false;
        state.version++;
    }
    taskEXIT_CRITICAL();
}

static void perform_job(config_job_t *job)
{
    config_status_t status;
    config_snapshot_t before;
    config_service_get_snapshot(&before);
    bool unchanged = job->kind == JOB_SAVE && before.loaded &&
        before.values.flags == job->values.flags &&
        !strcmp(before.values.ssid, job->values.ssid) &&
        !strcmp(before.values.password, job->values.password) &&
        !strcmp(before.values.api_key, job->values.api_key) &&
        !strcmp(before.values.city_id, job->values.city_id) &&
        before.values.wallpaper.source == job->values.wallpaper.source &&
        before.values.wallpaper.fit == job->values.wallpaper.fit &&
        before.values.wallpaper.builtin_id == job->values.wallpaper.builtin_id &&
        !strcmp(before.values.wallpaper.path, job->values.wallpaper.path);
    if (job->kind == JOB_LOAD) status = config_store_load(&job->values);
    // 相同配置只发布完成，不消耗 EEPROM 擦写寿命。
    else if (unchanged) status = CONFIG_SAVED;
    else status = (job->kind == JOB_RESET ? config_store_reset_wallpaper(&job->values.wallpaper) : config_store_save(&job->values)) ?
                  CONFIG_SAVED : CONFIG_STORAGE_ERROR;
    taskENTER_CRITICAL();
    state.status = status;
    state.loaded = true;
    state.busy = false;
    state.completed_id = job->id;
    if (status == CONFIG_READY || status == CONFIG_EMPTY || status == CONFIG_SAVED)
    {
        storage_loaded = true;
        bool weather_changed = strcmp(state.values.api_key, job->values.api_key) ||
                               strcmp(state.values.city_id, job->values.city_id);
        state.values = job->values;
        if (weather_changed || job->kind != JOB_SAVE)
        {
            state.weather_version++;
            memset(state.city_name, 0, sizeof(state.city_name));
        }
        if (job->city_name[0]) memcpy(state.city_name, job->city_name, sizeof(state.city_name));
        candidate_available = false;
    }
    else if (job->kind == JOB_LOAD) storage_loaded = false;
    state.version++;
    taskEXIT_CRITICAL();
    memset(job, 0, sizeof(*job));
}

void config_service_worker(void)
{
    config_job_t job = {0};
    job.kind = JOB_LOAD;
    perform_job(&job);
    for (;;)
        if (xQueueReceive(jobs, &job, portMAX_DELAY) == pdPASS) perform_job(&job);
}

void config_service_poll(uint32_t now_ms)
{
    (void)now_ms;
    taskENTER_CRITICAL();
    bool timeout = state.status == CONFIG_VALIDATING &&
        (TickType_t)(xTaskGetTickCount() - validation_started) >= pdMS_TO_TICKS(90000);
    uint32_t id = state.request_id;
    taskEXIT_CRITICAL();
    if (timeout) config_service_validation_complete(id, false, WEATHER_TIMEOUT, NULL);
}

const char *config_service_status_text(config_status_t status)
{
    switch (status)
    {
    case CONFIG_LOADING: return "正在读取配置";
    case CONFIG_READY: return "已加载配置";
    case CONFIG_EMPTY: return "请设置 Wi-Fi 和天气";
    case CONFIG_STORAGE_ERROR: return "存储失败，请检查 EEPROM 后重试";
    case CONFIG_CORRUPT: return "配置损坏，请确认恢复默认";
    case CONFIG_UNSUPPORTED: return "配置版本不支持，请确认恢复默认";
    case CONFIG_VALIDATING: return "正在验证，请稍候";
    case CONFIG_SAVING: return "正在保存，请稍候";
    case CONFIG_SAVED: return "已保存，断电后保留";
    case CONFIG_VALIDATION_ERROR: return "验证失败，可重试或保存后稍后验证";
    case CONFIG_VALIDATED: return "城市验证成功，请确认保存";
    default: return "配置错误";
    }
}
