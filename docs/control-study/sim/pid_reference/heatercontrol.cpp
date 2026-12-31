#include "heatercontrol.h"

static float limit(float value, float low, float high) {
  if (value < low) return low;
  if (value > high) return high;
  return value;
}

// *************
// * TempTrend *
// *************
void TempTrend::reset() {
  count = 0;
  next = 0;
}

void TempTrend::add(float temp, unsigned long now) {
  temps[next] = temp;
  times[next] = now;

  next = (next + 1) % SIZE;
  if (count < SIZE) count++;
}

bool TempTrend::isValid() const {
  if (count < SIZE / 2) return false;

  int newest = (next + SIZE - 1) % SIZE;
  int oldest = (next + SIZE - count) % SIZE;

  // readings every ~150 ms: more than a second between first and last
  return times[newest] - times[oldest] >= 1000;
}

float TempTrend::slope() const {
  if (!isValid()) return 0;

  int newest = (next + SIZE - 1) % SIZE;
  int oldest = (next + SIZE - count) % SIZE;

  // the sensor has a resolution of ~0.03 °C, so use the mean of two readings
  // on each end to get a calmer value
  int second_newest = (newest + SIZE - 1) % SIZE;
  int second_oldest = (oldest + 1) % SIZE;

  float new_temp = (temps[newest] + temps[second_newest]) / 2;
  float old_temp = (temps[oldest] + temps[second_oldest]) / 2;
  float new_time = (times[newest] - times[oldest]) - (times[newest] - times[second_newest]) / 2.0f;
  float old_time = (times[second_oldest] - times[oldest]) / 2.0f;

  return (new_temp - old_temp) / ((new_time - old_time) / 1000.0f);
}

// *****************
// * HeaterControl *
// *****************
void HeaterControl::reset() {
  current_power = 0;
  integral = 0;
  pending = 0;
  has_update = false;
  has_drive = false;
}

void HeaterControl::update(float temp, float target, float slope, unsigned long now, bool isSteaming) {
  float seconds = has_update ? (now - last_update) / 1000.0f : 0;

  // don't trust long gaps (e.g. after a sensor outage)
  if (seconds > 1) seconds = 0;

  last_update = now;
  has_update = true;

  float error = target - temp;

  if (isSteaming) {
    // steam needs all the power there is, so just full power below the target
    integral = 0;
    current_power = limit(error, 0, 1);
    return;
  }

  // the proportional and the differential part: the distance to the target,
  // with the temperature already on its way taken into account
  float base_power = CONTROL_KP * error - CONTROL_KD * slope;

  if (error > CONTROL_HEATUP_BAND) {
    // far below the target: full power, until the rest happens by itself
    integral = 0;
    current_power = base_power > 0 ? 1 : 0;
    return;
  }

  float power = base_power + integral;

  // the integral part only works close to the target and stops while the
  // heater can't follow anyway, else it would cause an overshoot
  bool isSaturated = (power >= 1 && error > 0) || (power <= 0 && error < 0);

  if (!isSaturated && error > -CONTROL_INTEGRAL_BAND && error < CONTROL_INTEGRAL_BAND) {
    integral = limit(integral + CONTROL_KI * error * seconds, 0, CONTROL_INTEGRAL_MAX);
  }

  current_power = limit(power, 0, 1);
}

bool HeaterControl::drive(bool isOn, unsigned long now) {
  float elapsed = has_drive ? (float) (now - last_drive) : 0;

  last_drive = now;
  has_drive = true;

  // Book the wanted on time against the time the heater was really on. This
  // way the mean power is right, no matter how irregular this method is called.
  pending += current_power * elapsed;
  if (isOn) pending -= elapsed;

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
