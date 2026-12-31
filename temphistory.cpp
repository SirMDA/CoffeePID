#include "temphistory.h"

void TempHistory::add(float temp, bool valid, bool isHeating) {
  int16_t value = HISTORY_NO_VALUE;

  // -200 °C to 320 °C fit into the 16 bits, anything else is not a real reading
  if (valid && temp > -200 && temp < 320) {
    value = (int16_t) (temp * 100 + (temp < 0 ? -0.5 : 0.5));
  }

  temps[count % HISTORY_SIZE] = value;
  flags[count % HISTORY_SIZE] = isHeating ? 1 : 0;
  count++;
}

uint32_t TempHistory::total() const {
  return count;
}

uint32_t TempHistory::first() const {
  return count > HISTORY_SIZE ? count - HISTORY_SIZE : 0;
}

int16_t TempHistory::tempAt(uint32_t seq) const {
  if (seq < first() || seq >= count) return HISTORY_NO_VALUE;

  return temps[seq % HISTORY_SIZE];
}

bool TempHistory::heatingAt(uint32_t seq) const {
  if (seq < first() || seq >= count) return false;

  return (flags[seq % HISTORY_SIZE] & 1) != 0;
}

