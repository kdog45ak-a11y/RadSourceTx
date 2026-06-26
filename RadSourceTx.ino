// RadSourceTx — BLE source telemetry transmitter for SadEyeSimV1
//
// Broadcasts 13-byte rad_source_tlm_t packets as BLE manufacturer data.
// Advertising interval: 20ms (matches TrackerNode for smooth detection).
//
// Serial commands (115200):
//   s         — print status
//   a <value> — set activity_code (0–65535, default 3000)
//   i <value> — set isotope_id (1=Cs137, 2=Co60, 3=Am241)

#include <bluefruit.h>

// ===================== Source identity =====================
static uint32_t g_sourceId = 0;

static uint32_t makeSourceId() {
#if defined(NRF_FICR)
  uint32_t a = NRF_FICR->DEVICEID[0];
  uint32_t b = NRF_FICR->DEVICEID[1];
  return a ^ (b * 2654435761u);
#else
  return 0xCAFEBABEu;
#endif
}

// ===================== Telemetry state =====================
static uint16_t g_seq          = 0;
static uint8_t  g_isotopeId    = 0x01;   // Cs-137
static uint16_t g_activityCode = 3000;
static uint16_t g_batteryMv    = 4000;

static uint32_t g_lastBattMs   = 0;
static constexpr uint32_t BATT_INTERVAL_MS = 30000;

// ===================== Packet buffer =====================
// 2 (company ID) + 13 (payload) = 15 bytes
static uint8_t g_pkt[15];

static void wr_le_u16(uint8_t* p, uint16_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)(v >> 8);
}

static void wr_le_u32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF);
  p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static void buildPacket() {
  wr_le_u16(&g_pkt[0], 0xFFFF);          // company ID
  g_pkt[2]  = 0x01;                       // proto_ver
  g_pkt[3]  = 0x01;                       // msg_type = TLM
  wr_le_u32(&g_pkt[4], g_sourceId);       // source_id
  wr_le_u16(&g_pkt[8], g_seq);            // seq
  g_pkt[10] = g_isotopeId;                // isotope_id
  wr_le_u16(&g_pkt[11], g_activityCode);  // activity_code
  wr_le_u16(&g_pkt[13], g_batteryMv);     // battery_mv
}

// ===================== Advertising =====================
static void startAdvertising() {
  Bluefruit.Advertising.stop();
  Bluefruit.Advertising.clearData();
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addManufacturerData(g_pkt, sizeof(g_pkt));
  Bluefruit.Advertising.setInterval(32, 32);   // 20ms
  Bluefruit.Advertising.setFastTimeout(0);
  Bluefruit.Advertising.start(0);
}

// ===================== Battery (VDDH via SAADC) =====================
static bool readBatteryMv(uint16_t &mv_out) {
  NRF_SAADC->RESOLUTION = SAADC_RESOLUTION_VAL_12bit;
  NRF_SAADC->CH[0].CONFIG =
    (SAADC_CH_CONFIG_GAIN_Gain1_4    << SAADC_CH_CONFIG_GAIN_Pos) |
    (SAADC_CH_CONFIG_REFSEL_Internal << SAADC_CH_CONFIG_REFSEL_Pos) |
    (SAADC_CH_CONFIG_TACQ_10us       << SAADC_CH_CONFIG_TACQ_Pos);
  NRF_SAADC->CH[0].PSELP = 0x0D;
  NRF_SAADC->CH[0].PSELN = SAADC_CH_PSELN_PSELN_NC;
  NRF_SAADC->EVENTS_STARTED = 0;
  NRF_SAADC->EVENTS_END     = 0;

  static int16_t raw = 0;
  NRF_SAADC->ENABLE        = 1;
  NRF_SAADC->RESULT.PTR    = (uint32_t)&raw;
  NRF_SAADC->RESULT.MAXCNT = 1;

  NRF_SAADC->TASKS_START = 1;
  uint32_t t0 = millis();
  while (!NRF_SAADC->EVENTS_STARTED) {
    if (millis() - t0 > 50) { NRF_SAADC->ENABLE = 0; return false; }
  }
  NRF_SAADC->TASKS_SAMPLE = 1;
  while (!NRF_SAADC->EVENTS_END) {
    if (millis() - t0 > 50) { NRF_SAADC->ENABLE = 0; return false; }
  }
  NRF_SAADC->EVENTS_END = 0;
  NRF_SAADC->ENABLE     = 0;

  if (raw < 0) raw = 0;
  mv_out = (uint16_t)((int32_t)raw * 12000 / 4095);
  return true;
}

static void updateBattery() {
  uint16_t mv;
  if (readBatteryMv(mv)) {
    g_batteryMv = mv;
  }
}

// ===================== Serial command handling =====================
static char g_cmdBuf[32];
static uint8_t g_cmdLen = 0;

static void processCommand() {
  g_cmdBuf[g_cmdLen] = '\0';

  if (g_cmdLen == 0) return;

  if (g_cmdBuf[0] == 's') {
    Serial.println("--- RadSourceTx Status ---");
    Serial.print("  source_id:     0x"); Serial.println(g_sourceId, HEX);
    Serial.print("  seq:           "); Serial.println(g_seq);
    Serial.print("  isotope_id:    "); Serial.print(g_isotopeId);
    switch (g_isotopeId) {
      case 1: Serial.println(" (Cs-137)"); break;
      case 2: Serial.println(" (Co-60)"); break;
      case 3: Serial.println(" (Am-241)"); break;
      default: Serial.println(" (unknown)"); break;
    }
    Serial.print("  activity_code: "); Serial.println(g_activityCode);
    Serial.print("  battery_mv:    "); Serial.println(g_batteryMv);
  }
  else if (g_cmdBuf[0] == 'a' && g_cmdLen > 2) {
    uint16_t val = (uint16_t)atoi(&g_cmdBuf[2]);
    g_activityCode = val;
    Serial.print("activity_code = "); Serial.println(g_activityCode);
  }
  else if (g_cmdBuf[0] == 'i' && g_cmdLen > 2) {
    uint8_t val = (uint8_t)atoi(&g_cmdBuf[2]);
    if (val >= 1 && val <= 3) {
      g_isotopeId = val;
      Serial.print("isotope_id = "); Serial.println(g_isotopeId);
    } else {
      Serial.println("isotope_id must be 1-3");
    }
  }
  else {
    Serial.println("Commands: s=status, a <val>=activity, i <1-3>=isotope");
  }
}

// ===================== Setup =====================
void setup() {
  Serial.begin(115200);
  delay(200);

  g_sourceId = makeSourceId();

  Bluefruit.begin();
  Bluefruit.setTxPower(8);
  Bluefruit.setName("RAD_SOURCE");

  updateBattery();
  g_lastBattMs = millis();

  buildPacket();
  startAdvertising();

  Serial.println("=== RadSourceTx ===");
  Serial.print("source_id: 0x"); Serial.println(g_sourceId, HEX);
  Serial.print("isotope:   "); Serial.println(g_isotopeId);
  Serial.print("activity:  "); Serial.println(g_activityCode);
  Serial.print("battery:   "); Serial.print(g_batteryMv); Serial.println(" mV");
  Serial.println("Commands: s=status, a <val>=activity, i <1-3>=isotope");
}

// ===================== Loop =====================
static uint32_t g_lastUpdateMs = 0;

void loop() {
  uint32_t now = millis();

  // Serial input
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (g_cmdLen > 0) {
        processCommand();
        g_cmdLen = 0;
      }
    } else if (g_cmdLen < sizeof(g_cmdBuf) - 1) {
      g_cmdBuf[g_cmdLen++] = c;
    }
  }

  // Battery refresh
  if (now - g_lastBattMs >= BATT_INTERVAL_MS) {
    g_lastBattMs = now;
    updateBattery();
  }

  // Refresh advertising data every 200ms with new seq
  if (now - g_lastUpdateMs >= 200) {
    g_lastUpdateMs = now;
    g_seq++;
    buildPacket();
    startAdvertising();
  }

  delay(5);
}
