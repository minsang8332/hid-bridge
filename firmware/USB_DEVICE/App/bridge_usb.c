#include "bridge_usb.h"
#include "usbd_cdc.h"
#include "usbd_ctlreq.h"
#include "usbd_ioreq.h"
#include <string.h>

/* Full-speed only. ST owns interfaces 0/1 and EP1/2. */
enum { HID_IF = 2, HID_IN = 0x83, HID_PACKET = 16 };
static uint8_t reports[] = {
    /* Mouse, ID 1: three buttons, padding, relative X/Y and wheel. */
    0x05,1, 0x09,2, 0xa1,1, 0x85,1, 0x09,1, 0xa1,0,
    0x05,9, 0x19,1, 0x29,3, 0x15,0, 0x25,1, 0x75,1, 0x95,3, 0x81,2,
    0x75,5, 0x95,1, 0x81,3, 0x05,1, 0x09,0x30, 0x09,0x31, 0x09,0x38,
    0x15,0x81, 0x25,127, 0x75,8, 0x95,3, 0x81,6, 0xc0, 0xc0,
    /* Keyboard, ID 2: modifiers, reserved byte and six key slots. */
    0x05,1, 0x09,6, 0xa1,1, 0x85,2, 0x05,7, 0x19,0xe0, 0x29,0xe7,
    0x15,0, 0x25,1, 0x75,1, 0x95,8, 0x81,2, 0x75,8, 0x95,1, 0x81,3,
    0x19,0, 0x29,0x65, 0x25,0x65, 0x95,6, 0x81,0, 0xc0
};
static const uint8_t association[] = {8,11,0,2,2,2,1,0};
static uint8_t hid[] = {
    9,4,HID_IF,0,1,3,0,0,0,
    9,0x21,0x11,1,0,1,0x22,sizeof reports,0,
    7,5,HID_IN,3,HID_PACKET,0,10
};
static uint8_t config[USB_CDC_CONFIG_DESC_SIZ + sizeof association + sizeof hid];
static volatile uint8_t busy;
static uint8_t report[12]; /* Pad for 32-bit FIFO reads. */

uint8_t BridgeUsb_Busy(void) { return busy; }

USBD_StatusTypeDef BridgeUsb_Send(USBD_HandleTypeDef *dev, uint8_t id,
                                 uint8_t code, uint8_t modifiers, int8_t dx, int8_t dy)
{
    if (busy || !dev->ep_in[HID_IN & 15].is_used) return USBD_BUSY;
    memset(report, 0, sizeof report);
    report[0] = id;
    if (id == 1) {
        report[1] = code;
        report[2] = (uint8_t)dx;
        report[3] = (uint8_t)dy;
    } else {
        report[1] = modifiers;
        report[3] = code;
    }
    busy = 1;
    USBD_StatusTypeDef rc = USBD_LL_Transmit(dev, HID_IN, report, id == 1 ? 5 : 9);
    if (rc != USBD_OK) busy = 0;
    return rc;
}

static uint8_t idle[3], neutral[9], zero[2];

static uint8_t *configuration(uint16_t *size)
{
    uint16_t n;
    uint8_t *cdc = USBD_CDC.GetFSConfigDescriptor(&n);
    if (n != USB_CDC_CONFIG_DESC_SIZ) {
        *size = 0;
        return NULL;
    }
    memcpy(config, cdc, 9);
    config[2] = sizeof config;
    config[4] = 3;
    memcpy(config + 9, association, sizeof association);
    memcpy(config + 9 + sizeof association, cdc + 9, n - 9);
    memcpy(config + n + sizeof association, hid, sizeof hid);
    *size = sizeof config;
    return config;
}

static uint8_t init(USBD_HandleTypeDef *dev, uint8_t cfg)
{
    uint8_t status = USBD_CDC.Init(dev, cfg);
    if (status != USBD_OK) return status;
    busy = 0;
    memset(idle, 0, sizeof idle);
    if (USBD_LL_OpenEP(dev, HID_IN, USBD_EP_TYPE_INTR, HID_PACKET) != USBD_OK) {
        USBD_CDC.DeInit(dev, cfg);
        return USBD_FAIL;
    }
    dev->ep_in[HID_IN & 15].is_used = 1;
    return USBD_OK;
}

static uint8_t deinit(USBD_HandleTypeDef *dev, uint8_t cfg)
{
    USBD_LL_CloseEP(dev, HID_IN);
    dev->ep_in[HID_IN & 15].is_used = 0;
    return USBD_CDC.DeInit(dev, cfg);
}

static uint8_t setup(USBD_HandleTypeDef *dev, USBD_SetupReqTypedef *req)
{
    if ((req->bmRequest & 0x1f) != 1 || req->wIndex < HID_IF)
        return USBD_CDC.Setup(dev, req);

    uint8_t id = LOBYTE(req->wValue);
    uint8_t type = HIBYTE(req->wValue);
    uint8_t *data = zero;
    uint16_t count = 0;
    if (req->wIndex != HID_IF) goto reject;
    if (req->bmRequest == 0x81) {
        switch (req->bRequest) {
        case USB_REQ_GET_DESCRIPTOR:
            if (id != 0) goto reject;
            if (type == 0x22) { data = reports; count = sizeof reports; }
            else if (type == 0x21) { data = hid + 9; count = 9; }
            break;
        case USB_REQ_GET_INTERFACE: count = 1; break;
        case USB_REQ_GET_STATUS: count = 2; break;
        }
    } else if (req->bmRequest == 1 && req->bRequest == USB_REQ_SET_INTERFACE &&
               !req->wValue && !req->wLength) {
        return USBD_OK;
    } else if (req->bmRequest == 0x21 && req->bRequest == 10 && id <= 2 && !req->wLength) {
        /* SET_IDLE with ID zero applies to both collections. */
        if (id != 2) idle[1] = type;
        if (id != 1) idle[2] = type;
        return USBD_OK;
    } else if (req->bmRequest == 0xa1 && id >= 1 && id <= 2) {
        if (req->bRequest == 2) { data = &idle[id]; count = 1; }
        if (req->bRequest == 1 && type == 1) {
            neutral[0] = id;
            data = neutral;
            count = id == 1 ? 5 : 9;
        }
    }
    if (count && req->wLength)
        return USBD_CtlSendData(dev, data, MIN(count, req->wLength));
reject:
    USBD_CtlError(dev, req);
    return USBD_FAIL;
}

static uint8_t dataIn(USBD_HandleTypeDef *dev, uint8_t ep)
{
    if (ep == (HID_IN & 15)) {
        busy = 0;
        return USBD_OK;
    }
    return USBD_CDC.DataIn(dev, ep);
}

USBD_ClassTypeDef *BridgeUsb_Class(void)
{
    static USBD_ClassTypeDef driver;
    driver = USBD_CDC;
    driver.Init = init;
    driver.DeInit = deinit;
    driver.Setup = setup;
    driver.DataIn = dataIn;
    driver.GetFSConfigDescriptor = configuration;
    return &driver;
}
