#include "bridge.h"
#include "keyboard.h"
#include "version.h"
#include "main.h"
#include "bridge_usb.h"
#include "usbd_cdc_if.h"
#include <string.h>

extern USBD_HandleTypeDef hUsbDeviceFS;

enum { MAX_LINE = 128, REPLY_SIZE = MAX_LINE + 8 };

/* Keep the OUT endpoint unarmed while its buffer belongs to the main loop.
 * USB backpressure protects an unread packet when the host is slow to read. */
static uint8_t *volatile packet;
static volatile uint32_t remaining;
static volatile uint8_t dtr;
static volatile uint8_t resetPending;

static char line[MAX_LINE + 2]; /* optional CR plus string terminator */
static size_t used;
static uint8_t overflow;
static uint32_t lastId;
static char lastLine[MAX_LINE + 1];
static size_t lastLength;
static char lastReply[REPLY_SIZE];
static char reply[REPLY_SIZE];
static uint8_t tx[REPLY_SIZE];

static uint32_t rxAt, txAt;

static void pulse(uint16_t pin, uint32_t *at)
{
    *at = HAL_GetTick();
    HAL_GPIO_WritePin(GPIOD, pin, GPIO_PIN_SET);
}

static void expire(uint16_t pin, uint32_t at)
{
    if ((GPIOD->ODR & pin) && HAL_GetTick() - at >= 50U)
        HAL_GPIO_WritePin(GPIOD, pin, GPIO_PIN_RESET);
}

void Bridge_Reset(void)
{
    packet = NULL;
    remaining = 0;
    dtr = 0;
    resetPending = 1;
}

void Bridge_SetDtr(uint8_t enabled)
{
    if (enabled != dtr) {
        dtr = enabled;
        resetPending = 1;
        remaining = 0;
    }
}

void Bridge_Receive(uint8_t *data, uint32_t length)
{
    remaining = dtr ? length : 0;
    packet = data;
}

static int isCommand(const char *body, const char *name)
{
    size_t n = strlen(name);
    return strncmp(body, name, n) == 0 && (body[n] == 0 || body[n] == ' ');
}

enum { MOVE, CLICK, KEY, RELEASE };
enum { MOUSE_ID = 1, KEY_ID = 2, STEPS = 20, STEP_MS = 12, HOLD_MS = 45 };
static struct {
    unsigned kind, step, count;
    uint32_t started, sent, interval;
    int8_t x, y, prevX, prevY;
    uint8_t code;
    KeyStroke key;
} action;
static size_t pendingResult;
static uint8_t releaseMask;

/* Rounded cumulative smoothstep positions keep the sum exact for either sign. */
static int8_t position(int target, int i, int n)
{
    int scale = n * n * n;
    int value = target * i * i * (3 * n - 2 * i);
    return (value + (target < 0 ? -scale : scale) / 2) / scale;
}

static void failAction(void)
{
    strcpy(reply + pendingResult, "ERR TRANSFER_FAILED\n");
    strcpy(lastReply, reply);
    pendingResult = 0;
    releaseMask = MOUSE_ID | KEY_ID;
}

static void pollAction(void)
{
    uint32_t now = HAL_GetTick();
    if (now - action.started >= 800U) {
        failAction();
        return;
    }
    if (BridgeUsb_Busy()) return;
    if (action.step == action.count) {
        pendingResult = 0;
        return;
    }
    if (action.step && now - action.sent < action.interval) return;
    uint8_t id = MOUSE_ID, code = 0, modifiers = 0;
    int8_t dx = 0, dy = 0;
    if (action.kind == MOVE) {
        int8_t x = position(action.x, action.step + 1, action.count);
        int8_t y = position(action.y, action.step + 1, action.count);
        dx = x - action.prevX;
        dy = y - action.prevY;
        action.prevX = x;
        action.prevY = y;
    } else if (action.kind == RELEASE) {
        if (action.step) id = KEY_ID;
    } else if (action.kind == KEY) {
        KeyStroke report = Keyboard_Report(action.key, action.step);
        id = KEY_ID;
        code = report.usage;
        modifiers = report.modifiers;
    } else {
        if (!action.step) code = action.code;
    }
    if (BridgeUsb_Send(&hUsbDeviceFS, id, code, modifiers, dx, dy) != USBD_OK) {
        failAction();
        return;
    }
    action.sent = now;
    ++action.step;
}

static int axis(const char **cursor, int8_t *value)
{
    const char *p = *cursor;
    int negative = *p == '-';
    if (negative) ++p;
    if (*p < '0' || *p > '9') return 0;
    if (*p == '0' && (negative || (p[1] >= '0' && p[1] <= '9'))) return 0;
    int n = 0;
    while (*p >= '0' && *p <= '9') {
        n = n * 10 + *p++ - '0';
        if (n > 127) return 0;
    }
    *value = (int8_t)(negative ? -n : n);
    *cursor = p;
    return 1;
}

static const char *dispatch(const char *body, size_t offset)
{
    if (strcmp(body, "PING") == 0) return "OK PONG";
    if (strcmp(body, "VERSION") == 0) return "OK VERSION 1";
    if (!strcmp(body, "FW_VERSION")) return "OK FW_VERSION " FW_VERSION;
    if (isCommand(body, "PING") || isCommand(body, "VERSION") || isCommand(body, "FW_VERSION"))
        return "ERR BAD_ARGUMENT";
    memset(&action, 0, sizeof action);
    action.count = 2;
    action.interval = HOLD_MS;
    const char *success;
    if (isCommand(body, "MOVE")) {
        const char *p = body + 4;
        if (*p++ != ' ' || !axis(&p, &action.x) || *p++ != ' ' || !axis(&p, &action.y))
            return "ERR BAD_ARGUMENT";
        if (!*p || !strcmp(p, " SMOOTH")) action.count = STEPS;
        else if (!strcmp(p, " INSTANT")) action.count = 1;
        else return "ERR BAD_ARGUMENT";
        action.kind = MOVE;
        action.interval = STEP_MS;
        success = "OK MOVE";
    } else if (isCommand(body, "CLICK")) {
        action.kind = CLICK;
        if (!strcmp(body, "CLICK LEFT")) action.code = 1;
        else if (!strcmp(body, "CLICK RIGHT")) action.code = 2;
        else return "ERR BAD_ARGUMENT";
        success = action.code == 1 ? "OK CLICK LEFT" : "OK CLICK RIGHT";
    } else if (isCommand(body, "KEY")) {
        action.kind = KEY;
        if (!body[3] || !Keyboard_Parse(body + 4, &action.key))
            return "ERR BAD_ARGUMENT";
        if (action.key.modifiers && action.key.usage) action.count = 4;
        static char result[MAX_LINE + 4];
        strcpy(result, "OK ");
        strcat(result, body);
        success = result;
    } else if (isCommand(body, "RELEASE")) {
        if (strcmp(body, "RELEASE")) return "ERR BAD_ARGUMENT";
        action.kind = RELEASE;
        action.interval = 0;
        success = "OK RELEASE";
    } else return "ERR UNKNOWN_COMMAND";
    /* A session reset may still be sending neutral reports. pollAction
     * waits for their completion before starting the next request. */
    action.started = HAL_GetTick();
    pendingResult = offset;
    return success;
}

static int validBody(const char *body, size_t length)
{
    if (!length || body[0] == ' ' || body[length - 1] == ' ') return 0;
    for (size_t i = 0; i < length; ++i) {
        char c = body[i];
        if (c == ' ' && i && body[i - 1] == ' ') return 0;
        if (!(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
            c != ' ' && c != '_' && c != '-' && !(c == '+' && !strncmp(body, "KEY ", 4))) return 0;
    }
    return 1;
}

static void processLine(size_t length)
{
    uint32_t id = 0;
    size_t n = 0;
    line[length] = 0;
    if (line[0] < '1' || line[0] > '9') goto invalidId;
    while (line[n] >= '0' && line[n] <= '9') {
        unsigned digit = (unsigned)(line[n++] - '0');
        if (id > (UINT32_MAX - digit) / 10U) goto invalidId;
        id = id * 10U + digit;
    }
    if (n < length && line[n] != ' ') goto invalidId;

    /* A key response echoes the bounded request plus OK and LF. */
    memcpy(reply, line, n);
    reply[n++] = ' ';
    if (id == lastId) {
        if (length == lastLength && memcmp(line, lastLine, length) == 0)
            strcpy(reply, lastReply);
        else
            strcpy(reply + n, "ERR ID_CONFLICT\n");
        return;
    }
    if (id != lastId + 1U ||
        (!lastId && (length != 6 || memcmp(line, "1 PING", 6) != 0))) {
        strcpy(reply + n, "ERR OUT_OF_SEQUENCE\n");
        return;
    }
    const char *result = n < length && validBody(line + n, length - n)
                       ? dispatch(line + n, n) : "ERR BAD_FORMAT";
    strcpy(reply + n, result);
    strcat(reply, "\n");
    lastId = id;
    lastLength = length;
    memcpy(lastLine, line, length);
    strcpy(lastReply, reply);
    return;

invalidId:
    strcpy(reply, "0 ERR BAD_FORMAT\n");
}

static void consume(uint8_t byte)
{
    if (byte != '\n') {
        if (used < MAX_LINE + 1) line[used++] = (char)byte;
        else overflow = 1;
        return;
    }
    if (used && line[used - 1] == '\r') --used;
    if (used || overflow) pulse(LD4_Pin, &rxAt);
    if (overflow || used > MAX_LINE) strcpy(reply, "0 ERR LINE_TOO_LONG\n");
    else if (used) processLine(used);
    used = 0;
    overflow = 0;
}

void Bridge_Poll(void)
{
    expire(LD4_Pin, rxAt);
    expire(LD3_Pin, txAt);
    if (!releaseMask && !resetPending && !packet && !reply[0]) return;

    /* Serialize a single byte or endpoint operation with USB reset/DTR.
     * Never wait for USB completion with interrupts disabled. */
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    if (resetPending) {
        used = 0;
        overflow = 0;
        lastId = 0;
        reply[0] = 0;
        pendingResult = 0;
        releaseMask = MOUSE_ID | KEY_ID;
        resetPending = 0;
    }
    if (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED && hUsbDeviceFS.pClassData) {
        if (releaseMask && !BridgeUsb_Busy()) {
            uint8_t id = (releaseMask & MOUSE_ID) ? MOUSE_ID : KEY_ID;
            if (BridgeUsb_Send(&hUsbDeviceFS, id, 0, 0, 0, 0) == USBD_OK)
                releaseMask &= ~id;
        } else if (pendingResult) {
            pollAction();
        } else if (reply[0] && dtr) {
            USBD_CDC_HandleTypeDef *cdc = hUsbDeviceFS.pClassData;
            if (!cdc->TxState) {
                size_t len = strlen(reply);
                memcpy(tx, reply, len);
                if (CDC_Transmit_FS(tx, (uint16_t)len) == USBD_OK) {
                    pulse(LD3_Pin, &txAt);
                    reply[0] = 0;
                }
            }
        } else if (packet && remaining) {
            uint8_t byte = *packet++;
            --remaining;
            consume(byte);
        } else if (packet && USBD_CDC_ReceivePacket(&hUsbDeviceFS) == USBD_OK) {
            packet = NULL;
        }
    }
    __set_PRIMASK(mask);
}
