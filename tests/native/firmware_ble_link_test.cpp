#include <array>
#include <cassert>
#include <cstring>
#include "BleLink.h"

using namespace BleLink;

struct FakeRadio {
  Reading current{-91, 18, 1, 1, 400, 32, 2};
  unsigned requests = 0, phyRequests = 0;
  Reading read() const { return current; }
  void requestTimeout(uint16_t interval, uint16_t latency, uint16_t units) {
    assert(interval == 32 && latency == 2 && units == 1000);
    ++requests;
  }
  void preferCoded() { ++phyRequests; }
};

static void negotiation(uint32_t start) {
  CodedGuard guard;
  FakeRadio radio;
  Session session;
  guard.select(1);
  assert(session.due(start));
  auto initial = session.sample(radio, guard, start, true);
  assert(initial.link.timeout == 400 && radio.requests == 1 && !radio.phyRequests);
  assert(!session.due(start + 999) && session.due(start + 1000));
  assert(initial.live(start + 2999) && !initial.live(start + 3000));
  radio.current.timeout = 1000;
  session.sample(radio, guard, start + 2999, true);
  session.sample(radio, guard, start + 3000, false);
  assert(!radio.phyRequests);
  auto pending = session.sample(radio, guard, start + 4000, true);
  assert(radio.phyRequests == 1 && pending.link.txPhy == 1 && !guard.allowed());
  radio.current.txPhy = radio.current.rxPhy = 3;
  session.sample(radio, guard, start + 18999, true);
  assert(!guard.allowed());
  session.sample(radio, guard, start + 19000, true);
  assert(guard.allowed() && radio.requests == 1 && radio.phyRequests == 1);
  radio.current.timeout = 1200;
  session.sample(radio, guard, start + 20000, true);
  assert(radio.requests == 1); // Do not reduce a longer negotiated timeout.
}

static void fallback() {
  CodedGuard guard;
  Session session;
  FakeRadio radio;
  // Neither procedure takes effect. Keep sampling, bound requests and
  // never turn a requested value into a reported one.
  for (uint32_t t = 0; t < 30000; t += 1000) {
    const auto sample = session.sample(radio, guard, t, true);
    assert(sample.link.timeout == 400 && sample.link.rxPhy == 1);
    assert(radio.requests == (t < 3000 ? 1u : t < 6000 ? 2u : 3u));
    assert(radio.phyRequests == unsigned(t >= 9000));
  }
  radio.current.timeout = 1000;
  guard.select(0);
  Session sameStation;
  sameStation.sample(radio, guard, 0, true);
  assert(radio.phyRequests == 1);
  guard.select(1);
  Session nextStation;
  nextStation.sample(radio, guard, 0, true);
  assert(radio.phyRequests == 2);
  // A disconnect during the PHY procedure must not create a retry loop.
  guard.select(1);
  Session reconnected;
  reconnected.sample(radio, guard, 0, true);
  assert(radio.phyRequests == 2);
  guard.select(2);
  radio.current = {};
  Session missing;
  assert(!missing.sample(radio, guard, 0, true).live(0));
  assert(radio.phyRequests == 2 && radio.requests == 3);
}

static void diagnostics() {
  std::array<char, 320> rows{};
  Snapshot s{{-94, 18, 3, 1, 1000, 32, 0}, 100};
  int n = appendRows(rows.data(), rows.size(), s, 100);
  assert(n > 0 && size_t(n) == strlen(rows.data()));
  assert(strstr(rows.data(), "\"LINK DBM\",\"value\":\"-94\""));
  assert(strstr(rows.data(), "\"BLE TX DBM\",\"value\":\"18\""));
  assert(strstr(rows.data(), "\"BLE TIMEOUT MS\",\"value\":\"10000\""));
  assert(strstr(rows.data(), "\"BLE PHY TX/RX\",\"value\":\"Coded/1M\""));
  assert(appendRows(rows.data(), n + 1, s, 100) == n);
  assert(appendRows(rows.data(), n, s, 100) == -1);
  assert(appendRows(rows.data(), 0, s, 100) == -1);
  assert(appendRows(rows.data(), rows.size(), s, 3100) > 0);
  assert(strstr(rows.data(), "\"LINK DBM\",\"value\":\"--\""));
  assert(appendRows(rows.data(), rows.size(), {}, 0) > 0);
  assert(strstr(rows.data(), "\"BLE TX DBM\",\"value\":\"--\""));
  assert(strstr(rows.data(), "\"BLE TIMEOUT MS\",\"value\":\"--\""));
  assert(strstr(rows.data(), "\"BLE PHY TX/RX\",\"value\":\"--/--\""));
  assert(!strcmp(phyName(2), "2M"));
}

int main() {
  negotiation(0);
  negotiation(UINT32_MAX - 500);
  fallback();
  diagnostics();
  for (bool retry : {false, true}) for (bool picker : {false, true}) for (bool same : {false, true}) {
    const auto plan = scanPlan(retry, picker, same);
    if (retry && !picker && same) assert(plan.windowMs == 160 && plan.seconds == 1);
    else assert(plan.windowMs == 80 && plan.seconds == 3);
  }
}
