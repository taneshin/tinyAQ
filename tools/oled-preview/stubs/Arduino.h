// Minimal stand-in for the Arduino core so src/config.h and src/screens.cpp
// compile on the host. Pin values mirror the m5stack_nanoc6 variant.
#pragma once

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const uint8_t SDA = 2;
static const uint8_t SCL = 1;
static const uint8_t BTN_PIN = 9;
static const uint8_t RGB_LED_PWR_PIN = 19;
static const uint8_t RGB_LED_DATA_PIN = 20;
