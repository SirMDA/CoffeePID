#include "heatercontrol.h"

static float limit(float value, float low, float high) {
  if (value < low) return low;
  if (value > high) return high;
  return value;
}

// *****************
// * HeaterControl *
// *****************
// one step of the boiler model
static void stepModel(float *state, float power, float load, float seconds) {
  float heater = MODEL_HEATER_GAIN * power - MODEL_HEATER_OUT * (state[0] - state[1]);
  float sensor = MODEL_SENSOR_IN * (state[0] - state[1]) - MODEL_SENSOR_OUT * (state[1] - state[2]) + load;
  float water = MODEL_WATER_IN * (state[1] - state[2]);

  state[0] += heater * seconds;
  state[1] += sensor * seconds;
  state[2] += water * seconds;
}

void HeaterControl::reset() {
  current_power = 0;
  has_update = false;
  pending = 0;
  has_drive = false;
}

void HeaterControl::update(float temp, float target, unsigned long now, bool isSteaming) {
  if (!has_update) {
    // start with a boiler at rest
    model[0] = model[1] = model[2] = temp;
    model_load = MODEL_IDLE_LOAD;
    trim = 0;

    for (int i = 0; i < MODEL_DELAY_STEPS; i++) delayed[i] = 0;

    delayed_next = 0;
    open_time = 0;
    open_on_time = 0;
    last_update = now;
    has_update = true;
  }

  float elapsed = (float) (now - last_update);
  last_update = now;

  // don't follow long gaps (e.g. after a blocking call), the observer corrects that
  if (elapsed > 1000) elapsed = MODEL_STEP;

  open_time += elapsed;

  int steps = (int) (open_time / MODEL_STEP);

  if (steps > 0) {
    float step_time = steps * (float) MODEL_STEP;
    float applied = limit(open_on_time / step_time, 0, 1);
    float seconds = MODEL_STEP / 1000.0f;

    open_time -= step_time;
    open_on_time = 0;

    // the model gets the power that reaches the boiler now
    for (int i = 0; i < steps; i++) {
      float arriving = delayed[delayed_next];

      delayed[delayed_next] = applied;
      delayed_next = (delayed_next + 1) % MODEL_DELAY_STEPS;

      stepModel(model, arriving, model_load, seconds);
    }

    // correct the model with the reading
    float deviation = (temp - model[1]) * steps * seconds;

    model[0] += OBSERVER_HEATER * deviation;
    model[1] += OBSERVER_SENSOR * deviation;
    model[2] += OBSERVER_WATER * deviation;
    model_load = limit(model_load + OBSERVER_LOAD * deviation, MODEL_LOAD_MIN, MODEL_LOAD_MAX);
  }

  float error = target - temp;

  if (isSteaming) {
    // steam needs all the power there is, so just full power below the target
    current_power = limit(error, 0, 1);
    return;
  }

  if (error > CONTROL_HEATUP_BAND) {
    current_power = 1;
    return;
  }

  // The model does not match the boiler exactly, which would leave the sensor
  // slightly next to the target. A very slow correction of the target removes
  // that, it only works close to the target.
  if (steps > 0 && error > -CONTROL_TRIM_BAND && error < CONTROL_TRIM_BAND) {
    trim = limit(trim - CONTROL_TRIM * error * steps * MODEL_STEP / 1000.0f, -CONTROL_TRIM_MAX, CONTROL_TRIM_MAX);
  }

  target -= trim;

  // where the boiler will be once the power on its way has arrived
  float ahead[3] = {model[0], model[1], model[2]};

  for (int i = 0; i < MODEL_DELAY_STEPS; i++) {
    stepModel(ahead, delayed[(delayed_next + i) % MODEL_DELAY_STEPS], model_load, MODEL_STEP / 1000.0f);
  }

  // the power and the heater temperature that hold the target against the load
  float hold_power = -model_load * MODEL_HEATER_OUT / (MODEL_SENSOR_IN * MODEL_HEATER_GAIN);
  float heater_target = target - model_load / MODEL_SENSOR_IN;

  float sensor_error = target - ahead[1];
  float water_error = target - ahead[2];

  // The sensor alone can't tell colder water from a load, so after a brew the
  // estimated water may stay below the target for minutes. Heating for that
  // would hold the sensor above the target, so this part fades out there.
  if (water_error > 0 && sensor_error < 0) {
    water_error *= limit(1 + sensor_error / CONTROL_WATER_FADE, 0, 1);
  }

  float power = hold_power
    + CONTROL_HEATER * (heater_target - ahead[0])
    + CONTROL_SENSOR * sensor_error
    + CONTROL_WATER * water_error;

  current_power = limit(power, 0, 1);
}

bool HeaterControl::drive(bool isOn, unsigned long now) {
  float elapsed = has_drive ? (float) (now - last_drive) : 0;

  last_drive = now;
  has_drive = true;

  // Book the wanted on time against the time the heater was really on. This
  // way the mean power is right, no matter how irregular this method is called.
  pending += current_power * elapsed;

  if (isOn) {
    pending -= elapsed;
    // the observer needs the power that was really applied
    open_on_time += elapsed;
  }

  pending = limit(pending, -500, 1500);

  if (current_power <= 0) {
    pending = 0;
    return false;
  }

  if (isOn) {
    return pending > 0;
  }

  return pending >= CONTROL_MIN_PULSE;
}
