#pragma once

// ESP32 pin backend for the InterruptStepper library (NEW_STEPPER_LIB).
// The library's generic Arduino backend writes the step HIGH and LOW back to back. On the ESP32 that
// pulse can be shorter than drivers need, so pulse() holds the step HIGH for 1 us, like AccelStepper's
// default minimum pulse width.

#if defined(ESP32) && defined(NEW_STEPPER_LIB)

    #include <Arduino.h>
    #include <rom/ets_sys.h>

    #define PIN_CUSTOM_IMPL
    #include "Pin.h"

template <uint8_t PIN> void Pin<PIN>::init()
{
    pinMode(PIN, OUTPUT);
}

template <uint8_t PIN> void inline __attribute__((always_inline)) Pin<PIN>::pulse()
{
    high();
    ets_delay_us(1);
    low();
}

template <uint8_t PIN> void inline __attribute__((always_inline)) Pin<PIN>::high()
{
    digitalWrite(PIN, HIGH);
}

template <uint8_t PIN> void inline __attribute__((always_inline)) Pin<PIN>::low()
{
    digitalWrite(PIN, LOW);
}

#endif
