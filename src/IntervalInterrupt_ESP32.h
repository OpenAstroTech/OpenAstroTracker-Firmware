#pragma once

// ESP32 timer backend for the InterruptStepper library (NEW_STEPPER_LIB).
// Each axis gets one of the four general purpose hardware timers. The step pulses come from the
// timer interrupt, so FreeRTOS tasks (Wi-Fi, lwIP, serial) can not delay them.
//
// The interrupts are allocated on the core that calls init(). Mount creates the steppers in setup(),
// which runs on core 1 (the Arduino loop core), and calls the stepper API only from core 1. The library
// calls stop() before it changes the state of a move and setInterval() or terminate() after it, so the
// paused timer keeps the interrupt away while the main loop changes that state. The Wi-Fi interrupts
// and tasks stay on core 0.
//
// The interrupt is not placed in IRAM, because the library's step handlers are in flash. While flash
// is written (EEPROM save, OTA), the interrupt is held off and the steps pause for some ms.

#if defined(ESP32) && defined(NEW_STEPPER_LIB)

    #include <Arduino.h>
    #include <driver/timer.h>
    #include <soc/timer_group_struct.h>

    #define CUSTOM_TIMER_INTERRUPT_IMPL
    #include "IntervalInterrupt.h"

/**
 * @brief The four general purpose hardware timers of the ESP32: group = ID / 2, index = ID % 2.
 */
enum class Timer : int
{
    TIMER_0 = 0,
    TIMER_1 = 1,
    TIMER_2 = 2,
    TIMER_3 = 3,
};

    // Timer clock: APB clock (80 MHz) / 5 = 16 MHz. This is the same tick rate as the AVR backend
    // (F_CPU = 16 MHz), so the acceleration ramps are the same on both platforms.
    #define ESP32_STEPPER_TIMER_DIVIDER 5
    #define ESP32_STEPPER_TIMER_FREQ    16000000UL

    // Shortest time from the end of the interrupt to the next alarm. If the counter is already past the
    // alarm value (interrupt held off, e.g. during a flash write), the alarm would only fire after the
    // 64 bit counter wraps. 32 ticks = 2 us.
    #define ESP32_STEPPER_MIN_ALARM_LEAD 32

template <Timer T> struct IntervalInterrupt_ESP32 {
    constexpr static timer_group_t GROUP = static_cast<timer_group_t>(static_cast<int>(T) / 2);
    constexpr static timer_idx_t INDEX   = static_cast<timer_idx_t>(static_cast<int>(T) % 2);

    static volatile timer_callback callback;
    static volatile uint32_t alarmTicks;   // Interval of the running period
    static volatile bool running;          // Counter is running (between setInterval() and stop())
    static volatile uint32_t pausedCount;  // Counter value when stop() paused a running timer
    static volatile uint32_t pausedAlarm;  // Interval of the period that stop() interrupted
    static bool initialized;

    // Set the counter to `value` for the running period only. timer_set_counter_value() writes the load
    // register, which the timer also uses at every auto-reload; leaving `value` there would shorten every
    // following period. So load `value`, then set the load register back to 0.
    static void setCounterOnce(uint64_t value)
    {
        timg_dev_t &dev               = (GROUP == TIMER_GROUP_0) ? TIMERG0 : TIMERG1;
        dev.hw_timer[INDEX].load_high = static_cast<uint32_t>(value >> 32);
        dev.hw_timer[INDEX].load_low  = static_cast<uint32_t>(value);
        dev.hw_timer[INDEX].reload    = 1;
        dev.hw_timer[INDEX].load_high = 0;
        dev.hw_timer[INDEX].load_low  = 0;
    }

    static void init()
    {
        // Slew and tracking steppers of one axis share a timer, so init() is called more than once.
        if (initialized)
        {
            return;
        }
        initialized = true;

        timer_config_t config = {};
        config.alarm_en       = TIMER_ALARM_EN;
        config.counter_en     = TIMER_PAUSE;
        config.intr_type      = TIMER_INTR_LEVEL;
        config.counter_dir    = TIMER_COUNT_UP;
        config.auto_reload    = TIMER_AUTORELOAD_EN;
        config.divider        = ESP32_STEPPER_TIMER_DIVIDER;
        timer_init(GROUP, INDEX, &config);
        timer_set_counter_value(GROUP, INDEX, 0);
        // Any free low/medium level interrupt (1 to 3). Only few lines exist per level, so asking for one
        // fixed level can fail for the second or later timer.
        const esp_err_t result = timer_isr_callback_add(GROUP, INDEX, isr, nullptr, 0);
        if (result != ESP_OK)
        {
            LOG(DEBUG_ANY, "[STEPPERS]: Timer %d interrupt could not be allocated: %s", static_cast<int>(T), esp_err_to_name(result));
        }
    }

    static void setInterval(uint32_t value)
    {
        // An interval shorter than the alarm lead would make isr() reload the counter past the alarm at
        // every interrupt, so the interrupt would never stop firing.
        if (value <= ESP32_STEPPER_MIN_ALARM_LEAD)
        {
            value = ESP32_STEPPER_MIN_ALARM_LEAD + 1;
        }
        if (xPortInIsrContext())
        {
            // Called from a step handler: the counter restarted from 0 when the alarm fired, so the
            // new value applies to the period that is already running. isr() handles a late counter.
            alarmTicks = value;
            timer_group_set_alarm_value_in_isr(GROUP, INDEX, value);
        }
        else
        {
            // Called from the main loop after stop(). If stop() interrupted a running period (for example
            // the library re-plans a speed change, such as at the start and end of a guide pulse), keep the
            // fraction of that period that had already passed, scaled to the new interval. Starting from 0
            // would delay the next step by up to one interval at every speed change, and those delays add up.
            uint64_t start = 0;
            if (pausedAlarm > 0)
            {
                start = static_cast<uint64_t>(pausedCount) * value / pausedAlarm;
                if (start + ESP32_STEPPER_MIN_ALARM_LEAD >= value)
                {
                    start = (value > ESP32_STEPPER_MIN_ALARM_LEAD) ? value - ESP32_STEPPER_MIN_ALARM_LEAD : 0;
                }
            }
            pausedCount = 0;
            pausedAlarm = 0;
            setCounterOnce(start);
            alarmTicks = value;
            timer_set_alarm_value(GROUP, INDEX, value);
            timer_set_alarm(GROUP, INDEX, TIMER_ALARM_EN);
            timer_start(GROUP, INDEX);
            running = true;
        }
    }

    static void stop()
    {
        timer_pause(GROUP, INDEX);
        // Keep the phase only when the main loop interrupts a running period to re-plan it. A move that ends in
        // the interrupt (terminate()) or a stop of an idle timer must not pass its phase on to a later move.
        if (running && !xPortInIsrContext())
        {
            uint64_t count = 0;
            timer_get_counter_value(GROUP, INDEX, &count);
            pausedCount = static_cast<uint32_t>(count);
            pausedAlarm = alarmTicks;
        }
        else
        {
            pausedCount = 0;
            pausedAlarm = 0;
        }
        running = false;
        timer_set_counter_value(GROUP, INDEX, 0);
    }

    static bool isr(void *)
    {
        const timer_callback fn = callback;
        if (fn != nullptr)
        {
            fn();
        }
        // fn() can end the move and stop the timer. Then there is no next alarm to recover.
        if (!running)
        {
            return false;
        }
        // If the counter is already at or past the alarm (this interrupt came late, or the new interval
        // is shorter than the time already counted), move it just before the alarm. Otherwise the alarm
        // would not fire again. The IDF interrupt handler re-enables the alarm after this function.
        const uint64_t now   = timer_group_get_counter_value_in_isr(GROUP, INDEX);
        const uint32_t alarm = alarmTicks;
        if (now + ESP32_STEPPER_MIN_ALARM_LEAD >= alarm)
        {
            setCounterOnce((alarm > ESP32_STEPPER_MIN_ALARM_LEAD) ? alarm - ESP32_STEPPER_MIN_ALARM_LEAD : 0);
        }
        return false;  // No task was woken
    }
};

template <Timer T> volatile timer_callback IntervalInterrupt_ESP32<T>::callback = nullptr;

template <Timer T> volatile uint32_t IntervalInterrupt_ESP32<T>::alarmTicks  = 0;
template <Timer T> volatile bool IntervalInterrupt_ESP32<T>::running         = false;
template <Timer T> volatile uint32_t IntervalInterrupt_ESP32<T>::pausedCount = 0;
template <Timer T> volatile uint32_t IntervalInterrupt_ESP32<T>::pausedAlarm = 0;

template <Timer T> bool IntervalInterrupt_ESP32<T>::initialized = false;

template <Timer T> void IntervalInterrupt<T>::init()
{
    IntervalInterrupt_ESP32<T>::init();
}

template <Timer T> void IntervalInterrupt<T>::setInterval(uint32_t value)
{
    IntervalInterrupt_ESP32<T>::setInterval(value);
}

template <Timer T> void IntervalInterrupt<T>::setCallback(timer_callback fn)
{
    IntervalInterrupt_ESP32<T>::callback = fn;
}

template <Timer T> void IntervalInterrupt<T>::stop()
{
    IntervalInterrupt_ESP32<T>::stop();
}

template <Timer T> const uint32_t IntervalInterrupt<T>::FREQ = ESP32_STEPPER_TIMER_FREQ;

#endif
