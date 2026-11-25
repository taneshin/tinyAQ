// Zigbee end device exposing the SEN66 readings to Home Assistant.
//
// Endpoint layout (see config.h for numbers and README for the details):
//   temperature + humidity  standard clusters 0x0402 / 0x0405
//   CO2                     standard cluster 0x040D
//   PM2.5                   standard cluster 0x042A
//   PM1.0, PM10, VOC, NOx   Analog Input clusters (0x000C), no standard exists
//   readings suspect        Binary Input cluster (0x000F)
//
// A value the sensor does not have (warm-up, fault flag, sensor failure) is
// written as the ZCL "invalid" value, which Home Assistant shows as unknown,
// instead of leaving the last good value to be re-reported as current.
#pragma once

#include "readings.h"

enum class ZigbeeState : uint8_t {
  Off,      // not paired and not pairing: standalone, the radio stays quiet
  Pairing,  // looking for a network after a button hold (ZB_PAIRING_WINDOW_MS)
  Joined,
  Failed,   // stack did not start (or a paired device could not rejoin at boot)
};

// What holding the button does in the current state.
enum class ZigbeeHoldAction : uint8_t {
  Pair,    // not paired: look for a network
  Forget,  // paired (or failed): leave the network and forget it
};

class ZigbeeLink {
 public:
  // Starts the stack. A paired device rejoins its network; an unpaired one
  // stays off until pair() is called.
  void begin();
  // `readings` holds NAN for every value that must be reported as unknown.
  // `suspect`: a fault, a power/fan warning or condensing humidity makes the
  // remaining readings untrustworthy.
  void update(uint32_t now, const Readings &readings, bool suspect);
  ZigbeeState state() const;
  ZigbeeHoldAction holdAction() const;
  // Seconds left to find a network, while pairing.
  uint32_t pairingSecondsLeft(uint32_t now) const;
  // True while the coordinator asked the device to identify itself.
  bool identifying(uint32_t now) const;
  // Looks for a network for ZB_PAIRING_WINDOW_MS (restarts the window while
  // already pairing). Does nothing while joined or failed.
  void pair(uint32_t now);
  // Leaves the network, erases the Zigbee settings and reboots; the device
  // then starts with Zigbee off.
  [[noreturn]] void forget();
};
