#ifndef TempHistory_h
#define TempHistory_h

#include <stdint.h>

// number of samples kept on the device - with a sample every 250 ms
// this covers the last 10 minutes and takes around 7 kB of RAM
#define HISTORY_SIZE      2400

// time between two samples (in ms)
#define HISTORY_INTERVAL  250

// stored instead of a temperature while there is no valid reading
#define HISTORY_NO_VALUE  INT16_MIN

// A ring buffer for the temperature and the heater state. Every sample has
// a sequence number, starting at 0 with the first sample after boot. A client
// can use it to only request the samples it doesn't know yet.
class TempHistory {
    public:
        // adds a sample, pass valid = false if there is no current reading
        void add(float temp, bool valid, bool heating);

        // number of samples recorded since boot, this is also the
        // sequence number the next sample will get
        uint32_t total() const;

        // sequence number of the oldest sample still in the buffer
        uint32_t first() const;

        // temperature in 1/100 °C or HISTORY_NO_VALUE
        int16_t tempAt(uint32_t seq) const;

        bool heatingAt(uint32_t seq) const;

    private:
        int16_t temps[HISTORY_SIZE];
        // bit 0: heating
        uint8_t flags[HISTORY_SIZE];
        uint32_t count = 0;
};

#endif
