#pragma once
#include <stdint.h>
#include <stdio.h>

namespace BleLink {
constexpr uint16_t TimeoutUnits = 1000; // 10 ms units, independent of connect() and telemetry expiry.
constexpr uint32_t SampleMs = 1000;
constexpr int8_t Unknown = 127; // HCI Read RSSI: measurement unavailable.

struct Reading {
  int8_t rssi = Unknown, txDbm = Unknown;
  uint8_t txPhy = 0, rxPhy = 0;
  uint16_t timeout = 0, interval = 0, latency = 0;
};

struct Snapshot {
  Reading link;
  uint32_t sampledAt = 0;
  bool live(uint32_t now) const {
    return link.rssi != Unknown && uint32_t(now - sampledAt) < 3 * SampleMs;
  }
};

inline const char *phyName(uint8_t phy) {
  switch (phy) {
    case 1: return "1M";
    case 2: return "2M";
    case 3: return "Coded";
    default: return "--";
  }
}

// Only report controller readbacks. An accepted command does not mean that
// the peer agreed, nor does the configured power measure radiated power.
inline int appendRows(char *out, size_t capacity, const Snapshot &state, uint32_t now) {
  char rssi[8] = "--", tx[8] = "--", timeout[12] = "--";
  const auto &link = state.link;
  if (state.live(now)) snprintf(rssi, sizeof(rssi), "%d", int(link.rssi));
  if (link.txDbm != Unknown) snprintf(tx, sizeof(tx), "%d", int(link.txDbm));
  if (link.timeout) snprintf(timeout, sizeof(timeout), "%u", unsigned(link.timeout) * 10);
  const int count = snprintf(out, capacity,
    ",{\"label\":\"LINK DBM\",\"value\":\"%s\",\"tone\":0}"
    ",{\"label\":\"BLE TX DBM\",\"value\":\"%s\",\"tone\":0}"
    ",{\"label\":\"BLE TIMEOUT MS\",\"value\":\"%s\",\"tone\":0}"
    ",{\"label\":\"BLE PHY TX/RX\",\"value\":\"%s/%s\",\"tone\":0}",
    rssi, tx, timeout, phyName(link.txPhy), phyName(link.rxPhy));
  return size_t(count) < capacity ? count : -1;
}

// A peer that rejects the PHY change, or disappears during it, gets the
// default PHY on the next connection. Never change the global PHY default.
class CodedGuard {
  uint32_t revision = 0;
  bool inhibited = false;
public:
  void select(uint32_t target) {
    if (target != revision) { revision = target; inhibited = false; }
  }
  bool allowed() const { return !inhibited; }
  void attempted() { inhibited = true; }
  void confirmed() { inhibited = false; }
};

// Owned by one BLE worker for the lifetime of one connection. Radio calls
// run outside the application lock, never in the NimBLE event callback.
class Session {
  uint32_t sampledAt = 0, lastRequest = 0;
  uint8_t timeoutAttempts = 0;
  bool sampled = false, codedTried = false;
public:
  bool due(uint32_t now) const { return !sampled || uint32_t(now - sampledAt) >= SampleMs; }

  template<class Radio>
  Snapshot sample(Radio &radio, CodedGuard &guard, uint32_t now, bool fresh) {
    sampled = true;
    sampledAt = now;
    const Reading reading = radio.read();
    const bool coded = reading.txPhy == 3 && reading.rxPhy == 3;
    const uint32_t elapsed = now - lastRequest;
    // Leave time for the asynchronous link-layer procedure to finish.
    // Limit retries even if the peer keeps restoring a shorter timeout.
    if (codedTried && coded && fresh && elapsed >= 15000) guard.confirmed();
    if ((timeoutAttempts || codedTried) && elapsed < 3000) return {reading, now};
    if (reading.timeout && reading.timeout < TimeoutUnits && reading.interval && timeoutAttempts < 3) {
      ++timeoutAttempts;
      lastRequest = now;
      radio.requestTimeout(reading.interval, reading.latency, TimeoutUnits);
    } else if (fresh && !coded && !codedTried && guard.allowed() && reading.txPhy && reading.rxPhy) {
      codedTried = true;
      lastRequest = now;
      guard.attempted();
      radio.preferCoded();
    }
    return {reading, now};
  }
};

// Only shorten discovery after a working link drops. A miss goes straight
// back to normal discovery. Never rely on an old picker entry for a retry.
struct ScanPlan {
  uint16_t windowMs;
  uint8_t seconds;
};
inline ScanPlan scanPlan(bool retry, bool picker, bool sameTarget) {
  return retry && !picker && sameTarget ? ScanPlan{160, 1} : ScanPlan{80, 3};
}
}
