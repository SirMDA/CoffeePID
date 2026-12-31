// Reference only: the PID controller that was used before the observer based
// controller. Kept here to reproduce the comparison, it is not part of the firmware.
#ifndef HeaterControl_h
#define HeaterControl_h

#include <stdint.h>

// *** control parameters ***
// The sensor sees the heater with a delay: after switching off, the temperature
// keeps rising for around 7 seconds. The values below are chosen for that. If
// you change the machine or the sensor position, you will most likely have to
// adjust them.

// proportional part: heater power (0..1) per °C below the target
#ifndef CONTROL_KP
#define CONTROL_KP 0.09f
#endif
// integral part: heater power per °C and second, it finds the power needed to
// hold the temperature, so the target is reached without a permanent offset
#ifndef CONTROL_KI
#define CONTROL_KI 0.002f
#endif
// differential part: heater power per °C/s, slows down on a rising temperature.
// CONTROL_KD / CONTROL_KP is the time (in s) the controller looks ahead.
#ifndef CONTROL_KD
#define CONTROL_KD 0.6f
#endif
// limits of the integral part and the range around the target where it is active
#define CONTROL_INTEGRAL_MAX   0.4f
#define CONTROL_INTEGRAL_BAND  2.0f
// more than this below the target the heater runs at full power, until the
// temperature is expected to reach the target without further heating
#define CONTROL_HEATUP_BAND    6.0f

// shortest time the heater is switched on (in ms)
#define CONTROL_MIN_PULSE      200

// The incline of the temperature in °C/s, measured over the last ~2 seconds.
class TempTrend {
    public:
        void reset();
        void add(float temp, unsigned long now);

        // false until there are enough readings
        bool isValid() const;
        float slope() const;

    private:
        static const int SIZE = 16;

        float temps[SIZE];
        unsigned long times[SIZE];
        int count = 0;
        int next = 0;
};

// Calculates the heater power from the temperature and turns it into
// on / off decisions for the relay.
class HeaterControl {
    public:
        void reset();

        // call with every new temperature reading, sets the heater power (0..1)
        void update(float temp, float target, float slope, unsigned long now, bool isSteaming);

        // call as often as possible with the current relay state,
        // returns if the relay should be switched on
        bool drive(bool isOn, unsigned long now);

        float power() const { return current_power; }
        float integralPart() const { return integral; }

    private:
        float current_power = 0;
        float integral = 0;

        bool has_update = false;
        unsigned long last_update = 0;

        // heater on time (in ms) that is still to deliver
        float pending = 0;
        bool has_drive = false;
        unsigned long last_drive = 0;
};

#endif
