#include "usbd_shortcut_hid.h"

#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "usbd_core.h"
#include "usbd_ioreq.h"

#define KEYBOARD_REPORT_ID 1U
#define CONSUMER_REPORT_ID 2U
#define KEYBOARD_REPORT_SIZE 9U
#define CONSUMER_REPORT_SIZE 3U
#define SHORTCUT_QUEUE_DEPTH 8U

// Report 1 是带修饰键的键盘报告，Report 2 是单个媒体键的 16 位 Usage。
static uint8_t report_descriptor[] =
{
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, KEYBOARD_REPORT_ID,
    0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
    0x75, 0x08, 0x95, 0x01, 0x81, 0x01,
    0x19, 0x00, 0x29, 0x65, 0x15, 0x00, 0x25, 0x65,
    0x75, 0x08, 0x95, 0x06, 0x81, 0x00, 0xC0,
    0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, CONSUMER_REPORT_ID,
    0x19, 0x00, 0x2A, 0xFF, 0x03, 0x15, 0x00, 0x26, 0xFF, 0x03,
    0x75, 0x10, 0x95, 0x01, 0x81, 0x00, 0xC0
};

_Static_assert(sizeof(report_descriptor) == USBD_SHORTCUT_HID_REPORT_DESC_SIZE,
               "HID report descriptor length mismatch");

static uint8_t hid_descriptor[] =
{
    USBD_SHORTCUT_HID_DESCRIPTOR_BYTES
};

typedef struct
{
    uint8_t modifiers;
    uint8_t key;
    uint16_t consumer_usage;
} shortcut_key_t;

static USBD_HandleTypeDef *hid_device;
static shortcut_key_t pending[SHORTCUT_QUEUE_DEPTH];
static uint8_t head;
static uint8_t count;
static bool in_flight;
static bool release_pending;
static uint8_t active_report_size;
static uint8_t input_report[KEYBOARD_REPORT_SIZE];
static uint8_t control_report[KEYBOARD_REPORT_SIZE];

static bool hid_ready(void)
{
    return hid_device != NULL && hid_device->dev_state == USBD_STATE_CONFIGURED;
}

static void start_next_report(void)
{
    if (!hid_ready() || in_flight || (!release_pending && count == 0U))
    {
        return;
    }

    if (release_pending)
    {
        // 保留 Report ID，只清零按键数据，释放刚刚发出的同类按键。
        memset(input_report + 1, 0, active_report_size - 1U);
    }
    else
    {
        shortcut_key_t key = pending[head];
        memset(input_report, 0, sizeof(input_report));
        if (key.consumer_usage != 0U)
        {
            input_report[0] = CONSUMER_REPORT_ID;
            input_report[1] = LOBYTE(key.consumer_usage);
            input_report[2] = HIBYTE(key.consumer_usage);
            active_report_size = CONSUMER_REPORT_SIZE;
        }
        else
        {
            input_report[0] = KEYBOARD_REPORT_ID;
            input_report[1] = key.modifiers;
            input_report[3] = key.key;
            active_report_size = KEYBOARD_REPORT_SIZE;
        }
    }

    // STM32 FS HAL 在此启动传输，缓冲区由 DataIn 完成回调接管。
    if (USBD_LL_Transmit(hid_device, USBD_SHORTCUT_HID_IN_EP,
                         input_report, active_report_size) == USBD_OK)
    {
        in_flight = true;
        if (!release_pending)
        {
            head = (head + 1U) % SHORTCUT_QUEUE_DEPTH;
            count--;
        }
        release_pending = !release_pending;
    }
}

void usbd_shortcut_hid_reset(USBD_HandleTypeDef *device)
{
    hid_device = device;
    head = 0U;
    count = 0U;
    in_flight = false;
    release_pending = false;
    active_report_size = 0U;
}

void usbd_shortcut_hid_data_in(void)
{
    in_flight = false;
    start_next_report();
}

void usbd_shortcut_hid_suspend(void)
{
    count = 0U;
}

void usbd_shortcut_hid_resume(void)
{
    start_next_report();
}

bool usbd_shortcut_hid_ready(void)
{
    taskENTER_CRITICAL();
    bool ready = hid_ready();
    taskEXIT_CRITICAL();
    return ready;
}

usbd_shortcut_result_t usbd_shortcut_hid_submit(uint8_t modifiers, uint8_t key,
                                               uint16_t consumer_usage)
{
    // USB 中断优先级允许 FreeRTOS 临界区保护队列与发送状态。
    taskENTER_CRITICAL();
    usbd_shortcut_result_t result = USBD_SHORTCUT_NOT_READY;
    if (hid_ready())
    {
        result = USBD_SHORTCUT_BUSY;
        if (count < SHORTCUT_QUEUE_DEPTH)
        {
            pending[(head + count) % SHORTCUT_QUEUE_DEPTH] =
                (shortcut_key_t){modifiers, key, consumer_usage};
            count++;
            start_next_report();
            result = USBD_SHORTCUT_SENT;
        }
    }
    taskEXIT_CRITICAL();
    return result;
}

void usbd_shortcut_hid_cancel_pending(void)
{
    taskENTER_CRITICAL();
    count = 0U;
    taskEXIT_CRITICAL();
}

static uint8_t send_control(USBD_HandleTypeDef *device, const USBD_SetupReqTypedef *request,
                            uint8_t *data, uint16_t size)
{
    return (uint8_t)USBD_CtlSendData(device, data, MIN(size, request->wLength));
}

uint8_t usbd_shortcut_hid_setup(USBD_HandleTypeDef *device,
                               const USBD_SetupReqTypedef *request)
{
    if (request->bmRequest == 0x81U && request->bRequest == USB_REQ_GET_DESCRIPTOR)
    {
        switch (HIBYTE(request->wValue))
        {
            case 0x21U:
                return send_control(device, request, hid_descriptor, sizeof(hid_descriptor));
            case 0x22U:
                return send_control(device, request, report_descriptor, sizeof(report_descriptor));
            default:
                return USBD_FAIL;
        }
    }

    uint8_t report_id = LOBYTE(request->wValue);
    if (report_id > CONSUMER_REPORT_ID)
    {
        return USBD_FAIL;
    }
    // 空闲周期为零时，只在实际按键状态变化时发送报告。
    if (request->bmRequest == 0x21U && request->bRequest == 0x0AU &&
        HIBYTE(request->wValue) == 0U && request->wLength == 0U)
    {
        return USBD_OK;
    }
    if (request->bmRequest == 0xA1U && request->bRequest == 0x02U)
    {
        control_report[0] = 0U;
        return send_control(device, request, control_report, 1U);
    }
    if (request->bmRequest == 0xA1U && request->bRequest == 0x01U &&
        HIBYTE(request->wValue) == 1U && report_id != 0U)
    {
        uint8_t size = report_id == KEYBOARD_REPORT_ID ? KEYBOARD_REPORT_SIZE : CONSUMER_REPORT_SIZE;
        memset(control_report, 0, size);
        control_report[0] = report_id;
        if (in_flight && release_pending && input_report[0] == report_id)
        {
            memcpy(control_report, input_report, size);
        }
        return send_control(device, request, control_report, size);
    }
    return USBD_FAIL;
}
