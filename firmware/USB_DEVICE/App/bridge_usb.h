#pragma once
#include "usbd_def.h"

USBD_ClassTypeDef *BridgeUsb_Class(void);

USBD_StatusTypeDef BridgeUsb_Send(USBD_HandleTypeDef *dev, uint8_t id, uint8_t code, uint8_t modifiers, int8_t dx, int8_t dy);
uint8_t BridgeUsb_Busy(void);
