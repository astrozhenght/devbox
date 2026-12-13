#ifndef USBD_SHORTCUT_HID_H
#define USBD_SHORTCUT_HID_H

#include <stdbool.h>
#include "usbd_def.h"

#define USBD_SHORTCUT_HID_INTERFACE 3U
#define USBD_SHORTCUT_HID_IN_EP 0x81U
#define USBD_SHORTCUT_HID_PACKET_SIZE 16U
#define USBD_SHORTCUT_HID_REPORT_DESC_SIZE 70U
#define USBD_SHORTCUT_HID_DESCRIPTOR_BYTES \
    9U, 0x21U, 0x11U, 0x01U, 0U, 1U, 0x22U, \
    LOBYTE(USBD_SHORTCUT_HID_REPORT_DESC_SIZE), HIBYTE(USBD_SHORTCUT_HID_REPORT_DESC_SIZE)

typedef enum
{
    USBD_SHORTCUT_SENT,
    USBD_SHORTCUT_NOT_READY,
    USBD_SHORTCUT_BUSY
} usbd_shortcut_result_t;

void usbd_shortcut_hid_reset(USBD_HandleTypeDef *device);
uint8_t usbd_shortcut_hid_setup(USBD_HandleTypeDef *device,
                               const USBD_SetupReqTypedef *request);
void usbd_shortcut_hid_data_in(void);
void usbd_shortcut_hid_suspend(void);
void usbd_shortcut_hid_resume(void);
bool usbd_shortcut_hid_ready(void);
usbd_shortcut_result_t usbd_shortcut_hid_submit(uint8_t modifiers, uint8_t key,
                                               uint16_t consumer_usage);
void usbd_shortcut_hid_cancel_pending(void);

#endif
