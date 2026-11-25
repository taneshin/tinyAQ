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
  Failed,     // stack did not start; device keeps working standalone
  Searching,  // not joined to a network (pairing mode)
  Joined,
};

class ZigbeeLink {
 public:
  void begin();
  // `readings` holds NAN for every value that must be reported as unknown.
  // `suspect`: a fault, a power/fan warning or condensing humidity makes the
  // remaining readings untrustworthy.
  void update(uint32_t now, const Readings &readings, bool suspect);
  ZigbeeState state() const;
  // True while the coordinator asked the device to identify itself.
  bool identifying(uint32_t now) const;
  // Leaves the network, erases Zigbee settings and reboots into pairing mode.
  void factoryReset();
};
