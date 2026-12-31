#ifndef HeaterControl_h
#define HeaterControl_h

#include <stdint.h>

// *** control parameters ***
// The sensor sits on the outside of the boiler, close to the heater. Measured
// on the machine, one second of full heater power does this to the sensor:
// nothing for 2-3 seconds, +1.7 °C after 17 seconds, then back to +0.6 °C
// within a minute. So the sensor shows three times more than what stays, and a
// controller that only looks at the sensor chases the echo of its own heating.
//
// Therefore the controller runs a small model of the boiler (heater, sensor
// position, water, dead time) along with the real one. It is corrected with
// every reading (an observer), which also gives an estimate of the load, e.g.
// the heat loss or cold water of a brew. The heater power is calculated from
// the estimated state, not from the sensor value alone.
//
// The values were fitted to recordings of the machine (Gaggia Classic, PT1000
// in place of the brew thermostat). With another machine or sensor position
// they have to be measured again.

// *** boiler model ***
// rise of the heater at full power (in °C/s)
#define MODEL_HEATER_GAIN      15.0443f
// heat flow heater -> sensor, seen from the heater and from the sensor (in 1/s)
#define MODEL_HEATER_OUT       0.0726683f
#define MODEL_SENSOR_IN        0.02f
// heat flow sensor -> water, seen from the sensor and from the water (in 1/s)
#define MODEL_SENSOR_OUT       0.0626705f
#define MODEL_WATER_IN         0.01f
// The model is calculated in steps of this length (in ms) ...
#define MODEL_STEP             150
// ... and the heater power reaches the boiler this many steps late (3.9 s)
#define MODEL_DELAY_STEPS      26
// load of the idling machine at brewing temperature (in °C/s), start value
#define MODEL_IDLE_LOAD        -0.027f
// limits for the estimated load (in °C/s)
#define MODEL_LOAD_MIN         -1.5f
#define MODEL_LOAD_MAX         0.5f

// *** observer ***
// how strong a difference between sensor and model corrects the model:
// heater, sensor, water (in 1/s) and load (in 1/s²)
#define OBSERVER_HEATER        0.6905f
#define OBSERVER_SENSOR        0.9569f
#define OBSERVER_WATER         0.09137f
#define OBSERVER_LOAD          0.513f

// *** controller ***
// heater power (0..1) per °C the estimated heater, sensor and water are below
// their targets
#define CONTROL_HEATER         0.0701f
#define CONTROL_SENSOR         0.1418f
#define CONTROL_WATER          0.2255f
// colder water is not heated for with the sensor this far above the target (in °C)
#ifndef CONTROL_WATER_FADE
#define CONTROL_WATER_FADE     0.2f
#endif
// very slow correction of the target (in °C per °C and second), so the sensor
// ends up at the target. It only works this close to the target (in °C) and
// is limited (in °C).
#ifndef CONTROL_TRIM
#define CONTROL_TRIM           0.01f
#endif
#define CONTROL_TRIM_BAND      0.5f
#define CONTROL_TRIM_MAX       0.5f
// more than this below the target the heater just runs at full power (in °C)
#define CONTROL_HEATUP_BAND    15.0f

// shortest time the heater is switched on (in ms)
#define CONTROL_MIN_PULSE      200

// Calculates the heater power from the temperature and turns it into
// on / off decisions for the relay.
class HeaterControl {
    public:
        void reset();

        // call with every new temperature reading, sets the heater power (0..1)
        void update(float temp, float target, unsigned long now, bool isSteaming);

        // call as often as possible with the current relay state,
        // returns if the relay should be switched on
        bool drive(bool isOn, unsigned long now);

        float power() const { return current_power; }

        // the estimated load (in °C/s), negative while the boiler loses heat
        float load() const { return model_load; }

        // the estimated temperatures: 0 = heater, 1 = sensor, 2 = water
        float estimate(int index) const { return model[index]; }

    private:
        float current_power = 0;

        bool has_update = false;
        unsigned long last_update = 0;

        // estimated temperatures: heater, sensor, water
        float model[3] = {0, 0, 0};
        float model_load = MODEL_IDLE_LOAD;
        // correction of the target (in °C)
        float trim = 0;
        // the applied heater power of the last steps, still on its way
        float delayed[MODEL_DELAY_STEPS];
        int delayed_next = 0;
        // time (in ms) not yet calculated by the model and the heater on time in it
        float open_time = 0;
        float open_on_time = 0;

        // heater on time (in ms) that is still to deliver
        float pending = 0;
        bool has_drive = false;
        unsigned long last_drive = 0;
};

#endif
