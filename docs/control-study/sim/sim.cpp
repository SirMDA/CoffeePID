// Closed loop simulation of the CoffeePID temperature control on the heater
// response measured on the machine (response.txt, written by fir.cpp).
//
// Build one binary per controller, see run.sh:
//   -DCTL_PID        the former PID controller (pid_reference/), gains via -DCONTROL_KP=... etc.
//   -DCTL_PREDICTOR  prediction from the measured response plus an estimated load
//   (none)           the controller of the firmware (../../../heatercontrol.cpp)
//
// Usage: sim table            results for the measured boiler and four deviating boilers
//        sim trace <file>     time series of the measured boiler: idle, brew, wake up
#include "heatercontrol.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <vector>

const int K = 60;            // length of the response (s)
double g[K], gConst, gTemp;  // response of the incline (°C/s per 1 s bin), idle loss, dependence on temperature
double cum[K];
std::vector<double> brewLoad; // cooling of a brew (°C/s, 1 s bins), written by dist.cpp
// the load was taken from a recording with the PID controller; scaled so that the
// simulated PID controller shows the dip measured on the machine (93.3 °C)
const double BREW_SCALE = 0.55;

static double lim(double v, double a, double b) { return v < a ? a : v > b ? b : v; }

struct Plant {
  double gain = 1, slow = 1, T = 95, dt = 0.05;
  std::vector<double> u, w; size_t n = 0;
  double kernel(double tau) const {
    double x = tau / slow - 0.5; if (x < 0) x = 0;
    int i = (int) x; if (i >= K - 1) return 0;
    double f = x - i; return gain * (g[i] * (1 - f) + g[i + 1] * f) / slow;
  }
  void init(double T0, double u0) {
    T = T0; int N = (int) (K * slow / dt) + 1; u.assign(N, u0); w.resize(N);
    for (int i = 0; i < N; i++) w[i] = kernel((i + 0.5) * dt) * dt;
    n = 0;
  }
  void step(bool on, double load) {
    size_t N = u.size(); u[n % N] = on ? 1 : 0; n++;
    double s = 0; size_t j = (n - 1) % N;
    for (size_t i = 0; i < N; i++) { s += w[i] * u[j]; j = j ? j - 1 : N - 1; }
    T += dt * (s + gConst + gTemp * (T - 95) / 10 + load);
  }
};

#ifdef CTL_PREDICTOR
// one step prediction: the power that brings the temperature to the target in
// HORIZON seconds, given what the past power still does and the estimated load
#ifndef HORIZON
#define HORIZON 12
#endif
struct Predictor {
  double hist[K], load, acc = 0, time = 0, tempSum = 0, prevTemp = 0, power = 0; int count = 0; bool first = true; double stepResponse = 0;
  void init(double u0) {
    for (int k = 0; k < K; k++) hist[k] = u0;
    load = gConst; stepResponse = 0;
    for (int m = 0; m < HORIZON; m++) stepResponse += cum[m];
  }
  void update(double T, double target, double applied, double seconds) {
    acc += applied * seconds; time += seconds; tempSum += T; count++;
    if (time >= 1) {
      double mean = tempSum / count;
      for (int k = K - 1; k > 0; k--) hist[k] = hist[k - 1];
      hist[0] = acc / time;
      if (!first) {
        double expected = gTemp * (mean - 95) / 10;
        for (int k = 0; k < K; k++) expected += g[k] * hist[k];
        load = lim(load + ((mean - prevTemp) / time - expected - load) * 0.4, -1.5, 0.5);
      }
      first = false; prevTemp = mean; acc = time = tempSum = 0; count = 0;
    }
    double ahead = T + load * HORIZON;
    for (int k = 0; k < K; k++) { int i = k + HORIZON; ahead += hist[k] * ((i < K ? cum[i] : cum[K - 1]) - cum[k]); }
    power = lim((target - ahead) / stepResponse, 0, 1);
  }
};
#endif

struct Result {
  double idleMin = 1e9, idleMax = -1e9, brewMin = 1e9, brewMax = -1e9, tail = 0, wakePeak = -1e9, wakeTime = -1;
};

// scenario "brew": 300 s idle, a brew, 220 s more. scenario "wake": start at 88 °C after standby
Result run(double gain, double slow, bool wake, FILE *trace) {
  Plant plant; plant.gain = gain; plant.slow = slow;
  double holdPower = -gConst / (gain * cum[K - 1]);
  plant.init(wake ? 88 : 95, wake ? 0 : holdPower);
  bool on = false; double nextRead = 0, power = 0; Result r; double total = wake ? 240 : 520;
#ifdef CTL_PREDICTOR
  Predictor ctl; ctl.init(wake ? 0 : holdPower); double pending = 0, onTime = 0;
#else
  HeaterControl ctl;
#ifdef CTL_PID
  TempTrend trend;
#endif
#endif
  for (double t = 0; t < total; t += plant.dt) {
    unsigned long ms = (unsigned long) (t * 1000) + 1000;
    double load = 0;
    if (!wake && t >= 300) { size_t i = (size_t) (t - 300); if (i < brewLoad.size()) load = brewLoad[i] * BREW_SCALE; }
    if (t >= nextRead) {
      double reading = round(plant.T / 0.034) * 0.034; // resolution of the sensor
#ifdef CTL_PREDICTOR
      ctl.update(reading, 95, onTime / 0.15, 0.15); onTime = 0; power = ctl.power;
#elif defined(CTL_PID)
      trend.add(reading, ms); ctl.update(reading, 95, trend.slope(), ms, false); power = ctl.power();
#else
      ctl.update(reading, 95, ms, false); power = ctl.power();
#endif
      nextRead += 0.15;
    }
#ifdef CTL_PREDICTOR
    pending += power * 50; if (on) pending -= 50; pending = lim(pending, -500, 1500);
    if (power <= 0) { pending = 0; on = false; } else if (on) on = pending > 0; else on = pending >= 200;
    if (on) onTime += plant.dt;
#else
    on = ctl.drive(on, ms);
#endif
    plant.step(on, load);
    if (trace && fmod(t, 0.5) < plant.dt) fprintf(trace, "%s,%.1f,%.3f,%.3f\n", wake ? "wake" : "brew", t, plant.T, power);
    if (wake) { r.wakePeak = fmax(r.wakePeak, plant.T); if (r.wakeTime < 0 && plant.T >= 94.5) r.wakeTime = t; }
    else {
      if (t >= 120 && t < 300) { r.idleMin = fmin(r.idleMin, plant.T); r.idleMax = fmax(r.idleMax, plant.T); }
      if (t >= 300 && t < 420) { r.brewMin = fmin(r.brewMin, plant.T); r.brewMax = fmax(r.brewMax, plant.T); }
      if (t >= 345) r.tail += fabs(plant.T - 95) * plant.dt / 175;
    }
  }
  return r;
}

int main(int argc, char **argv) {
  FILE *f = fopen("response.txt", "r"); if (!f) { fprintf(stderr, "run fir first\n"); return 1; }
  for (int k = 0; k < K; k++) fscanf(f, "%lf", &g[k]);
  fscanf(f, "%lf%lf", &gConst, &gTemp); fclose(f);
  double s = 0; for (int k = 0; k < K; k++) { s += g[k]; cum[k] = s; }
  f = fopen("brewload.txt", "r"); if (!f) { fprintf(stderr, "run dist first\n"); return 1; }
  double x; while (fscanf(f, "%lf", &x) == 1) brewLoad.push_back(x); fclose(f);

  if (argc > 2 && !strcmp(argv[1], "trace")) {
    FILE *o = fopen(argv[2], "w"); fprintf(o, "scenario,t,temp,power\n");
    run(1, 1, false, o); run(1, 1, true, o); fclose(o); return 0;
  }
  const char *names[] = {"as measured", "heater 30% weaker", "heater 40% stronger", "30% slower", "20% faster"};
  double gains[] = {1, 0.7, 1.4, 1, 1}, slows[] = {1, 1, 1, 1.3, 0.8};
  printf("boiler,idle_min,idle_max,brew_min,brew_max,after_brew_mean_dev,wake_peak,wake_time_s\n");
  for (int i = 0; i < 5; i++) {
    Result r = run(gains[i], slows[i], false, nullptr), w = run(gains[i], slows[i], true, nullptr);
    printf("%s,%.2f,%.2f,%.2f,%.2f,%.2f,%.1f,%.0f\n", names[i], r.idleMin, r.idleMax, r.brewMin, r.brewMax, r.tail, w.wakePeak, w.wakeTime);
  }
  return 0;
}
