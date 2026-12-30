// The core as plain C, for Swift. The Linux app uses the C++ headers directly.
//
// Strings belong to the object that returned them and last until its next call.
// Objects are not thread-safe, but may be handed from one thread to another.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Which parts of an fd_state are set.
enum { FD_STATUS = 1, FD_BATTERY = 2, FD_GPS = 4, FD_ATTITUDE = 8, FD_POSITION = 16 };

typedef struct {
  bool armed;
  const char* mode;
  double battery;                // percent
  int fix, satellites;           // satellites is -1 when unknown
  double roll, pitch, yaw;       // degrees
  double north, east, down;      // metres
  double velNorth, velEast, velDown;
  bool localPosition;            // false if made from latitude and longitude
  int mavlink;                   // protocol version of the last frame, live only
} fd_state;

// Live MAVLink from one vehicle. The app receives the datagrams itself.
typedef struct fd_live fd_live;
fd_live* fd_live_new(void);
void fd_live_free(fd_live* live);
// One whole datagram. Signed frames are dropped, because nothing here can verify them.
void fd_live_feed(fd_live* live, const uint8_t* bytes, size_t size, int system, double now);
// Applies fed messages up to the next one that changes something, and returns what changed.
// Returns 0 when none are left.
int fd_live_next(fd_live* live, fd_state* state);

// A recorded flight: PX4 .ulg or MAVLink .tlog.
typedef struct fd_run fd_run;
fd_run* fd_run_open(const char* path, char* error, size_t errorSize);  // NULL and a reason on failure
void fd_run_free(fd_run* run);
int fd_run_vehicles(const fd_run* run);
const char* fd_run_vehicle(const fd_run* run, int index);
void fd_run_select(fd_run* run, int vehicle);  // everything below is about this vehicle

double fd_run_start(const fd_run* run);
double fd_run_end(const fd_run* run);
int fd_run_state(fd_run* run, double t, fd_state* state);  // returns the parts known at that time

int fd_signals(void);
const char* fd_signal_name(int signal);
const char* fd_signal_unit(int signal);
bool fd_run_has(const fd_run* run, int signal);
// At most `limit` points. Longer curves keep the lowest and highest value of each stretch.
size_t fd_run_curve(const fd_run* run, int signal, double from, double to, double* t, double* value, size_t limit);
// North, east, down for each point of the flown path or the reference.
size_t fd_run_path(const fd_run* run, bool reference, double from, double to, float* ned, size_t limit);

typedef struct {
  double rmse, rmseXY, rmseZ, peak;  // cm
  double peakTime;
  double solverMean, solverPeak, frequencyMean;  // ms, Hz
} fd_stats;  // NaN where there is nothing to measure
fd_stats fd_run_stats(const fd_run* run, double from, double to);

enum { FD_ERROR_PEAK, FD_SLOW_SOLVE, FD_MODE, FD_GAP };
int fd_run_events(const fd_run* run);
const char* fd_run_event(const fd_run* run, int index, double* t, int* kind);

// Adds the reference of the uavlib-ros2 figure-eight, which PX4 does not log. False if not flown.
bool fd_run_rebuild_reference(fd_run* run);
// Finds where run b follows the reference that run a followed in [from, to]. Returns NULL, or why not.
const char* fd_run_match(fd_run* a, double from, double to, const fd_run* b, double* offset, double* residual);

#ifdef __cplusplus
}
#endif
