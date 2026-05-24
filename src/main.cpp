#include <Arduino.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <stdint.h>
#include <string.h>

#if __has_include("secrets.h")
#include "secrets.h"
#endif

#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif

#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif

#ifndef MQTT_HOST
#define MQTT_HOST "core-mosquitto"
#endif

#ifndef MQTT_PORT
#define MQTT_PORT 1883
#endif

#ifndef MQTT_USER
#define MQTT_USER "mqtt-user"
#endif

#ifndef MQTT_PASSWORD
#define MQTT_PASSWORD ""
#endif

#ifndef MQTT_BASE_TOPIC
#define MQTT_BASE_TOPIC "mqtt/workshop/mr60bha1"
#endif

#ifndef MQTT_CLIENT_ID
#define MQTT_CLIENT_ID "xiao-esp32s3-mr60bha1"
#endif

#ifndef MR60_UART_RX_PIN
#define MR60_UART_RX_PIN 44
#endif

#ifndef MR60_UART_TX_PIN
#define MR60_UART_TX_PIN 43
#endif

#ifndef MR60_DEFAULT_BAUD
#define MR60_DEFAULT_BAUD 115200
#endif

#ifndef ENABLE_PRESENCE_ON_BOOT
#define ENABLE_PRESENCE_ON_BOOT 1
#endif

namespace {

constexpr uint8_t kFrameHead1 = 0x53;
constexpr uint8_t kFrameHead2 = 0x59;
constexpr uint8_t kFrameEnd1 = 0x54;
constexpr uint8_t kFrameEnd2 = 0x43;
constexpr uint8_t kControlPresence = 0x80;
constexpr size_t kMaxRadarPayload = 64;

HardwareSerial RadarSerial(1);
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

struct RadarFrame {
  uint8_t control = 0;
  uint8_t command = 0;
  uint16_t length = 0;
  uint8_t payload[kMaxRadarPayload] = {};
  uint8_t checksum = 0;
};

struct PresenceState {
  bool hasPresenceFunction = false;
  bool presenceFunctionEnabled = false;
  bool hasPresence = false;
  bool presence = false;
  bool hasMotion = false;
  uint8_t motionCode = 0;
  bool hasBodyMovement = false;
  uint8_t bodyMovement = 0;
  bool hasDistance = false;
  uint16_t distanceCm = 0;
  bool hasPosition = false;
  float xM = 0.0f;
  float yM = 0.0f;
  float zM = 0.0f;
  uint32_t lastUpdateMs = 0;
  char lastEvent[32] = "boot";
};

PresenceState presenceState;

String baseTopic() {
  String base = MQTT_BASE_TOPIC;
  while (base.endsWith("/")) {
    base.remove(base.length() - 1);
  }
  return base;
}

String topicFor(const char *suffix) {
  String topic = baseTopic();
  topic += "/";
  topic += suffix;
  return topic;
}

bool wifiConfigured() {
  return strlen(WIFI_SSID) > 0;
}

bool mqttAuthConfigured() {
  return strlen(MQTT_USER) > 0;
}

String mqttClientId() {
  String id = MQTT_CLIENT_ID;
  id += "-";
  id += String(static_cast<uint32_t>(ESP.getEfuseMac()), HEX);
  return id;
}

const char *motionLabel(uint8_t code) {
  switch (code) {
    case 0x00:
      return "none";
    case 0x01:
      return "stationary";
    case 0x02:
      return "moving";
    default:
      return "unknown";
  }
}

uint8_t normalizedPresenceCommand(uint8_t command) {
  switch (command) {
    case 0x80:
      return 0x00;
    case 0x81:
      return 0x01;
    case 0x82:
      return 0x02;
    case 0x83:
      return 0x03;
    case 0x84:
      return 0x04;
    case 0x85:
      return 0x05;
    default:
      return command;
  }
}

const char *presenceEventName(uint8_t normalizedCommand) {
  switch (normalizedCommand) {
    case 0x00:
      return "presence_function";
    case 0x01:
      return "presence";
    case 0x02:
      return "motion";
    case 0x03:
      return "body_movement";
    case 0x04:
      return "distance";
    case 0x05:
      return "position";
    default:
      return "unknown_presence";
  }
}

float signedCentimetersToMeters(uint8_t highByte, uint8_t lowByte) {
  const uint16_t raw = (static_cast<uint16_t>(highByte) << 8) | lowByte;
  float meters = static_cast<float>(raw & 0x7FFF) / 100.0f;
  if ((raw & 0x8000) != 0) {
    meters = -meters;
  }
  return meters;
}

uint16_t bigEndianU16(uint8_t highByte, uint8_t lowByte) {
  return (static_cast<uint16_t>(highByte) << 8) | lowByte;
}

void publishText(const char *suffix, const char *value, bool retained = true) {
  if (!mqtt.connected()) {
    return;
  }

  const String topic = topicFor(suffix);
  mqtt.publish(topic.c_str(), value, retained);
}

void publishUInt(const char *suffix, uint32_t value, bool retained = true) {
  char buffer[16];
  snprintf(buffer, sizeof(buffer), "%lu", static_cast<unsigned long>(value));
  publishText(suffix, buffer, retained);
}

void publishInt(const char *suffix, int32_t value, bool retained = true) {
  char buffer[16];
  snprintf(buffer, sizeof(buffer), "%ld", static_cast<long>(value));
  publishText(suffix, buffer, retained);
}

void publishFloat(const char *suffix, float value, bool retained = true) {
  char buffer[24];
  snprintf(buffer, sizeof(buffer), "%.2f", static_cast<double>(value));
  publishText(suffix, buffer, retained);
}

void publishStateJson(bool retained) {
  if (!mqtt.connected()) {
    return;
  }

  JsonDocument doc;
  doc["device"] = MQTT_CLIENT_ID;
  doc["event"] = presenceState.lastEvent;
  doc["uptime_ms"] = millis();
  doc["wifi_rssi_dbm"] = WiFi.RSSI();

  if (presenceState.hasPresenceFunction) {
    doc["presence_function_enabled"] = presenceState.presenceFunctionEnabled;
  }
  if (presenceState.hasPresence) {
    doc["presence"] = presenceState.presence;
  }
  if (presenceState.hasMotion) {
    doc["motion_code"] = presenceState.motionCode;
    doc["motion"] = motionLabel(presenceState.motionCode);
    doc["moving"] = presenceState.motionCode == 0x02;
  }
  if (presenceState.hasBodyMovement) {
    doc["body_movement"] = presenceState.bodyMovement;
  }
  if (presenceState.hasDistance) {
    doc["distance_cm"] = presenceState.distanceCm;
    doc["distance_m"] = static_cast<float>(presenceState.distanceCm) / 100.0f;
  }
  if (presenceState.hasPosition) {
    JsonObject position = doc["position_m"].to<JsonObject>();
    position["x"] = presenceState.xM;
    position["y"] = presenceState.yM;
    position["z"] = presenceState.zM;
  }

  char payload[768];
  const size_t size = serializeJson(doc, payload, sizeof(payload));
  if (size == 0 || size >= sizeof(payload)) {
    Serial.println("MQTT state JSON did not fit in buffer");
    return;
  }

  const String topic = topicFor("state");
  mqtt.publish(topic.c_str(), payload, retained);
}

void hexEncodePayload(const RadarFrame &frame, char *out, size_t outSize) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  if (outSize == 0) {
    return;
  }

  size_t index = 0;
  for (uint16_t i = 0; i < frame.length && index + 2 < outSize; ++i) {
    out[index++] = kHex[(frame.payload[i] >> 4) & 0x0F];
    out[index++] = kHex[frame.payload[i] & 0x0F];
  }
  out[index] = '\0';
}

void publishEventJson(const RadarFrame &frame, const char *eventName, bool parsed) {
  if (!mqtt.connected()) {
    return;
  }

  char payloadHex[(kMaxRadarPayload * 2) + 1];
  hexEncodePayload(frame, payloadHex, sizeof(payloadHex));

  JsonDocument doc;
  doc["device"] = MQTT_CLIENT_ID;
  doc["event"] = eventName;
  doc["parsed"] = parsed;
  doc["control"] = frame.control;
  doc["command"] = frame.command;
  doc["length"] = frame.length;
  doc["payload_hex"] = payloadHex;
  doc["uptime_ms"] = millis();

  char payload[512];
  const size_t size = serializeJson(doc, payload, sizeof(payload));
  if (size == 0 || size >= sizeof(payload)) {
    Serial.println("MQTT event JSON did not fit in buffer");
    return;
  }

  const String topic = topicFor("event");
  mqtt.publish(topic.c_str(), payload, false);
}

void publishPresenceScalars(uint8_t normalizedCommand) {
  switch (normalizedCommand) {
    case 0x00:
      publishText("presence_function_enabled", presenceState.presenceFunctionEnabled ? "1" : "0");
      break;
    case 0x01:
      publishText("presence", presenceState.presence ? "1" : "0");
      publishText("presence_text", presenceState.presence ? "present" : "clear");
      break;
    case 0x02:
      publishUInt("motion_code", presenceState.motionCode);
      publishText("motion", motionLabel(presenceState.motionCode));
      publishText("moving", presenceState.motionCode == 0x02 ? "1" : "0");
      break;
    case 0x03:
      publishUInt("body_movement", presenceState.bodyMovement);
      break;
    case 0x04:
      publishUInt("distance_cm", presenceState.distanceCm);
      publishFloat("distance_m", static_cast<float>(presenceState.distanceCm) / 100.0f);
      break;
    case 0x05:
      publishFloat("position_x_m", presenceState.xM);
      publishFloat("position_y_m", presenceState.yM);
      publishFloat("position_z_m", presenceState.zM);
      break;
    default:
      break;
  }
}

bool parsePresenceFrame(const RadarFrame &frame) {
  if (frame.control != kControlPresence) {
    return false;
  }

  const uint8_t command = normalizedPresenceCommand(frame.command);
  bool parsed = true;

  switch (command) {
    case 0x00:
      if (frame.length < 1) {
        parsed = false;
        break;
      }
      presenceState.hasPresenceFunction = true;
      presenceState.presenceFunctionEnabled = frame.payload[0] == 0x01;
      break;
    case 0x01:
      if (frame.length < 1) {
        parsed = false;
        break;
      }
      presenceState.hasPresence = true;
      presenceState.presence = frame.payload[0] == 0x01;
      break;
    case 0x02:
      if (frame.length < 1) {
        parsed = false;
        break;
      }
      presenceState.hasMotion = true;
      presenceState.motionCode = frame.payload[0];
      break;
    case 0x03:
      if (frame.length < 1) {
        parsed = false;
        break;
      }
      presenceState.hasBodyMovement = true;
      presenceState.bodyMovement = frame.payload[0];
      break;
    case 0x04:
      if (frame.length < 2) {
        parsed = false;
        break;
      }
      presenceState.hasDistance = true;
      presenceState.distanceCm = bigEndianU16(frame.payload[0], frame.payload[1]);
      break;
    case 0x05:
      if (frame.length < 6) {
        parsed = false;
        break;
      }
      presenceState.hasPosition = true;
      presenceState.xM = signedCentimetersToMeters(frame.payload[0], frame.payload[1]);
      presenceState.yM = signedCentimetersToMeters(frame.payload[2], frame.payload[3]);
      presenceState.zM = signedCentimetersToMeters(frame.payload[4], frame.payload[5]);
      break;
    default:
      parsed = false;
      break;
  }

  presenceState.lastUpdateMs = millis();
  snprintf(presenceState.lastEvent, sizeof(presenceState.lastEvent), "%s", presenceEventName(command));

  publishPresenceScalars(command);
  publishStateJson(true);
  publishEventJson(frame, presenceState.lastEvent, parsed);

  Serial.print("Presence MQTT event: ");
  Serial.println(presenceState.lastEvent);
  return true;
}

bool readRadarFrame(RadarFrame &frame) {
  enum class ParseState {
    WaitHead1,
    WaitHead2,
    ReadControl,
    ReadCommand,
    ReadLengthHigh,
    ReadLengthLow,
    ReadPayload,
    ReadChecksum,
    ReadEnd1,
    ReadEnd2,
  };

  static ParseState state = ParseState::WaitHead1;
  static RadarFrame workingFrame;
  static uint16_t payloadIndex = 0;
  static uint16_t checksumSum = 0;
  static bool checksumOk = false;

  while (RadarSerial.available() > 0) {
    const uint8_t byte = static_cast<uint8_t>(RadarSerial.read());

    switch (state) {
      case ParseState::WaitHead1:
        if (byte == kFrameHead1) {
          workingFrame = RadarFrame{};
          checksumSum = byte;
          state = ParseState::WaitHead2;
        }
        break;

      case ParseState::WaitHead2:
        if (byte == kFrameHead2) {
          checksumSum += byte;
          state = ParseState::ReadControl;
        } else if (byte == kFrameHead1) {
          checksumSum = byte;
        } else {
          state = ParseState::WaitHead1;
        }
        break;

      case ParseState::ReadControl:
        workingFrame.control = byte;
        checksumSum += byte;
        state = ParseState::ReadCommand;
        break;

      case ParseState::ReadCommand:
        workingFrame.command = byte;
        checksumSum += byte;
        state = ParseState::ReadLengthHigh;
        break;

      case ParseState::ReadLengthHigh:
        workingFrame.length = static_cast<uint16_t>(byte) << 8;
        checksumSum += byte;
        state = ParseState::ReadLengthLow;
        break;

      case ParseState::ReadLengthLow:
        workingFrame.length |= byte;
        checksumSum += byte;
        if (workingFrame.length > kMaxRadarPayload) {
          Serial.println("Dropped oversized radar frame");
          state = ParseState::WaitHead1;
        } else {
          payloadIndex = 0;
          state = workingFrame.length == 0 ? ParseState::ReadChecksum : ParseState::ReadPayload;
        }
        break;

      case ParseState::ReadPayload:
        workingFrame.payload[payloadIndex++] = byte;
        checksumSum += byte;
        if (payloadIndex >= workingFrame.length) {
          state = ParseState::ReadChecksum;
        }
        break;

      case ParseState::ReadChecksum:
        workingFrame.checksum = byte;
        checksumOk = (static_cast<uint8_t>(checksumSum & 0xFF) == byte);
        state = ParseState::ReadEnd1;
        break;

      case ParseState::ReadEnd1:
        state = byte == kFrameEnd1 ? ParseState::ReadEnd2 : ParseState::WaitHead1;
        break;

      case ParseState::ReadEnd2:
        state = ParseState::WaitHead1;
        if (byte == kFrameEnd2 && checksumOk) {
          frame = workingFrame;
          return true;
        }
        Serial.println("Dropped radar frame with invalid checksum or footer");
        break;
    }
  }

  return false;
}

void sendRadarCommand(uint8_t control, uint8_t command, const uint8_t *payload, uint16_t length) {
  if (length > kMaxRadarPayload) {
    length = kMaxRadarPayload;
  }

  uint8_t frame[6 + kMaxRadarPayload + 3] = {
    kFrameHead1,
    kFrameHead2,
    control,
    command,
    static_cast<uint8_t>((length >> 8) & 0xFF),
    static_cast<uint8_t>(length & 0xFF),
  };

  uint16_t checksum = 0;
  for (size_t i = 0; i < 6; ++i) {
    checksum += frame[i];
  }

  for (uint16_t i = 0; i < length && i < kMaxRadarPayload; ++i) {
    frame[6 + i] = payload[i];
    checksum += payload[i];
  }

  const size_t checksumIndex = 6 + length;
  frame[checksumIndex] = static_cast<uint8_t>(checksum & 0xFF);
  frame[checksumIndex + 1] = kFrameEnd1;
  frame[checksumIndex + 2] = kFrameEnd2;

  RadarSerial.write(frame, checksumIndex + 3);
  RadarSerial.flush();
}

void ensureWifi() {
  static uint32_t nextAttemptMs = 0;
  static bool warnedAboutConfig = false;

  if (WiFi.status() == WL_CONNECTED) {
    return;
  }

  if (!wifiConfigured()) {
    if (!warnedAboutConfig || millis() > nextAttemptMs) {
      Serial.println("Wi-Fi is not configured. Create include/secrets.h from include/secrets.h.example.");
      warnedAboutConfig = true;
      nextAttemptMs = millis() + 30000;
    }
    return;
  }

  if (millis() < nextAttemptMs) {
    return;
  }

  Serial.print("Connecting Wi-Fi SSID: ");
  Serial.println(WIFI_SSID);
  WiFi.disconnect(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  nextAttemptMs = millis() + 10000;
}

void ensureMqtt() {
  static uint32_t nextAttemptMs = 0;

  if (WiFi.status() != WL_CONNECTED || mqtt.connected()) {
    return;
  }

  if (millis() < nextAttemptMs) {
    return;
  }

  const String clientId = mqttClientId();
  const String availabilityTopic = topicFor("availability");

  Serial.print("Connecting MQTT broker: ");
  Serial.print(MQTT_HOST);
  Serial.print(":");
  Serial.println(MQTT_PORT);

  bool connected = false;
  if (mqttAuthConfigured()) {
    connected = mqtt.connect(
        clientId.c_str(),
        MQTT_USER,
        MQTT_PASSWORD,
        availabilityTopic.c_str(),
        1,
        true,
        "offline");
  } else {
    connected = mqtt.connect(
        clientId.c_str(),
        availabilityTopic.c_str(),
        1,
        true,
        "offline");
  }

  if (connected) {
    Serial.println("MQTT connected");
    mqtt.publish(availabilityTopic.c_str(), "online", true);
    publishStateJson(true);
  } else {
    Serial.print("MQTT connect failed, state=");
    Serial.println(mqtt.state());
  }

  nextAttemptMs = millis() + 5000;
}

void publishWifiStatusPeriodically() {
  static uint32_t nextPublishMs = 0;
  if (!mqtt.connected() || millis() < nextPublishMs) {
    return;
  }

  publishInt("wifi_rssi_dbm", WiFi.RSSI());
  publishUInt("uptime_ms", millis(), false);
  nextPublishMs = millis() + 30000;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);

  RadarSerial.setRxBufferSize(4096);
  RadarSerial.begin(MR60_DEFAULT_BAUD, SERIAL_8N1, MR60_UART_RX_PIN, MR60_UART_TX_PIN);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.setHostname(MQTT_CLIENT_ID);

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setBufferSize(1024);
  mqtt.setKeepAlive(30);

  Serial.println("MR60BHA1 presence MQTT firmware started");
  Serial.print("Radar RX pin: ");
  Serial.print(MR60_UART_RX_PIN);
  Serial.print(", TX pin: ");
  Serial.println(MR60_UART_TX_PIN);

#if ENABLE_PRESENCE_ON_BOOT
  const uint8_t enablePresence[] = {0x01};
  sendRadarCommand(kControlPresence, 0x00, enablePresence, sizeof(enablePresence));
  Serial.println("Sent MR60BHA1 human presence function enable command");
#endif

  ensureWifi();
}

void loop() {
  ensureWifi();
  ensureMqtt();
  mqtt.loop();
  publishWifiStatusPeriodically();

  RadarFrame frame;
  while (readRadarFrame(frame)) {
    parsePresenceFrame(frame);
  }

  yield();
}
