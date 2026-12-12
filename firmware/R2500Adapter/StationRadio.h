#pragma once
#include "BleLink.h"
#include <BLEDevice.h>
#include <esp_bt.h>

#if defined(CONFIG_NIMBLE_ENABLED)
#include <host/ble_gap.h>

namespace BleLink {
class StationRadio {
  const uint16_t handle;
  static constexpr auto power = ESP_PWR_LVL_P18;
public:
  static void prepare() {
    // Initiating a connection and sending an active scan request precede
    // allocation of a connection handle. Do not change advertising power.
    esp_ble_tx_power_set_enhanced(ESP_BLE_ENHANCED_PWR_TYPE_INIT, 0, power);
    esp_ble_tx_power_set_enhanced(ESP_BLE_ENHANCED_PWR_TYPE_SCAN, 0, power);
  }
  explicit StationRadio(uint16_t id) : handle(id) {
    esp_ble_tx_power_set_enhanced(ESP_BLE_ENHANCED_PWR_TYPE_CONN, handle, power);
  }
  Reading read() const {
    Reading result;
    ble_gap_conn_desc desc{};
    if (ble_gap_conn_find(handle, &desc)) return result;
    result.timeout = desc.supervision_timeout;
    result.interval = desc.conn_itvl;
    result.latency = desc.conn_latency;
    int8_t rssi;
    if (!ble_gap_conn_rssi(handle, &rssi) && rssi >= -127 && rssi <= 20) result.rssi = rssi;
    const auto level = esp_ble_tx_power_get_enhanced(ESP_BLE_ENHANCED_PWR_TYPE_CONN, handle);
    if (level <= ESP_PWR_LVL_P18) result.txDbm = int8_t((int(level) - int(ESP_PWR_LVL_N0)) * 3);
    else if (level == ESP_PWR_LVL_P20) result.txDbm = 20;
    uint8_t tx, rx;
    if (!ble_gap_read_le_phy(handle, &tx, &rx)) {
      result.txPhy = tx;
      result.rxPhy = rx;
    }
    return result;
  }
  void requestTimeout(uint16_t interval, uint16_t latency, uint16_t timeout) const {
    ble_gap_upd_params params{};
    params.itvl_min = params.itvl_max = interval;
    params.latency = latency;
    params.supervision_timeout = timeout;
    ble_gap_update_params(handle, &params);
  }
  void preferCoded() const {
    // The controller negotiates with the peer. Keep the existing connection
    // on rejection and observe the actual PHY on the next sample.
    ble_gap_set_prefered_le_phy(handle, BLE_GAP_LE_PHY_CODED_MASK, BLE_GAP_LE_PHY_CODED_MASK,
                                BLE_GAP_LE_PHY_CODED_S8);
  }
};
}
#endif
