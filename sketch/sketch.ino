#include <WiFi.h>
#include <PubSubClient.h>
#include <LiquidCrystal.h>
#include "esp_sleep.h"

LiquidCrystal lcd(2, 4, 5, 18, 19, 21);

const char* ssid        = "Wokwi-GUEST";
const char* password    = "";
const char* mqtt_server = "broker.hivemq.com";
const int   mqtt_port   = 1883;
const char* clientID    = "ESP32_Wokwi_Home";

#define relay1_pin  13
#define relay2_pin  12
#define relay3_pin  14
#define relay4_pin  27
#define button1_pin 26
#define button2_pin 25
#define button3_pin 33
#define button4_pin 32

#define shutter_up_pin    22
#define shutter_down_pin  23

// PIR capteur de mouvement pour le salon
#define pir_salon_pin     34
unsigned long lastMotionTime = 0;
bool autoLightOn = false;
const unsigned long PIR_AUTO_OFF_MS = 120000;
bool lastMotionState = false;

int  shutter_position  = 0;
int  shutter_target    = 0;
unsigned long lastShutterMove = 0;
const int SHUTTER_STEP_MS = 100;

#define SLEEP_BETWEEN_LOOPS_MS  10
#define NO_ACTIVITY_TIMEOUT_MS  30000
unsigned long lastActivityTime = 0;

int relay_state[5] = {0, 0, 0, 0, 0};

WiFiClient   espClient;
PubSubClient client(espClient);

void control_relay(int n, int state) {
  relay_state[n] = state;
  int pin = (n==1) ? relay1_pin :
            (n==2) ? relay2_pin :
            (n==3) ? relay3_pin : relay4_pin;
  digitalWrite(pin, state);

  String topic = "home/relay" + String(n) + "/state";
  client.publish(topic.c_str(), state ? "1" : "0", true);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Relay " + String(n) + (state ? " ON " : " OFF"));
  lcd.setCursor(0, 1);
  lcd.print(state ? "Lumiere allumee" : "Lumiere eteinte");

  Serial.println("Relay " + String(n) + " = " + String(state));
  lastActivityTime = millis();
}

void setShutter(int target) {
  if (target < 0)   target = 0;
  if (target > 100) target = 100;
  shutter_target = target;
  lastActivityTime = millis();

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Volet -> " + String(target));
  lcd.setCursor(0, 1);
  if      (target == 0)   lcd.print("Fermeture...");
  else if (target == 100) lcd.print("Ouverture...");
  else                    lcd.print("Position " + String(target));

  Serial.println("Volet cible = " + String(target));
}

void updateShutter() {
  if (shutter_position < shutter_target) {
    digitalWrite(shutter_up_pin,   HIGH);
    digitalWrite(shutter_down_pin, LOW);
  } else if (shutter_position > shutter_target) {
    digitalWrite(shutter_up_pin,   LOW);
    digitalWrite(shutter_down_pin, HIGH);
  } else {
    digitalWrite(shutter_up_pin,   LOW);
    digitalWrite(shutter_down_pin, LOW);
  }

  if (shutter_position == shutter_target) return;
  if (millis() - lastShutterMove < SHUTTER_STEP_MS) return;

  lastShutterMove = millis();
  if (shutter_position < shutter_target) shutter_position++;
  else                                   shutter_position--;

  if (shutter_position % 10 == 0 || shutter_position == shutter_target) {
    client.publish("home/shutter/position",
                   String(shutter_position).c_str(), true);
    Serial.println("Volet position = " + String(shutter_position));
  }
  lastActivityTime = millis();
}

// Lecture du capteur PIR : auto-allumage salon si mouvement
void checkMotion() {
  bool motion = (digitalRead(pir_salon_pin) == HIGH);

  // Publier sur MQTT quand l'etat PIR change
  if (motion != lastMotionState) {
    client.publish("home/pir/salon", motion ? "1" : "0", true);
    Serial.println(motion ? "PIR: mouvement detecte" : "PIR: plus de mouvement");
    lastMotionState = motion;
  }

  // Allumage auto si mouvement et lampe eteinte
  if (motion) {
    lastMotionTime = millis();
    if (relay_state[1] == 0) {
      control_relay(1, 1);
      autoLightOn = true;
      Serial.println("PIR: auto-allumage salon");
    }
  }

  // Extinction auto apres 2 minutes sans mouvement (si allumee par PIR)
  if (autoLightOn && relay_state[1] == 1
      && millis() - lastMotionTime > PIR_AUTO_OFF_MS) {
    control_relay(1, 0);
    autoLightOn = false;
    Serial.println("PIR: auto-extinction salon (2 min inactivite)");
  }

  // Si l'utilisateur a eteint manuellement, desactiver le mode auto
  if (autoLightOn && relay_state[1] == 0) {
    autoLightOn = false;
  }
}

void callback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (int i = 0; i < length; i++) msg += (char)payload[i];
  int val = (msg == "1") ? 1 : 0;

  String t = String(topic);
  Serial.println("MQTT recu: " + t + " = " + msg);

  if      (t == "home/relay1/cmd") { control_relay(1, val); autoLightOn = false; }
  else if (t == "home/relay2/cmd") control_relay(2, val);
  else if (t == "home/relay3/cmd") control_relay(3, val);
  else if (t == "home/relay4/cmd") control_relay(4, val);
  else if (t == "home/shutter/cmd") {
    if      (msg == "up"   || msg == "UP")   setShutter(100);
    else if (msg == "down" || msg == "DOWN") setShutter(0);
    else if (msg == "stop" || msg == "STOP") setShutter(shutter_position);
    else                                     setShutter(msg.toInt());
  }

  lastActivityTime = millis();
}

void reconnect() {
  while (!client.connected()) {
    Serial.println("Connexion MQTT...");
    lcd.clear();
    lcd.print("MQTT connect...");
    if (client.connect(clientID)) {
      Serial.println("MQTT connecte!");
      client.subscribe("home/relay1/cmd");
      client.subscribe("home/relay2/cmd");
      client.subscribe("home/relay3/cmd");
      client.subscribe("home/relay4/cmd");
      client.subscribe("home/shutter/cmd");
      client.publish("home/system/status", "ESP32 Online", true);
      lcd.clear();
      lcd.print("MQTT OK!");
      lastActivityTime = millis();
    } else {
      Serial.println("Echec, retry dans 3s");
      delay(3000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  lcd.begin(16, 2);
  lcd.print("Home Automation");
  lcd.setCursor(0, 1);
  lcd.print("Demarrage...");

  pinMode(relay1_pin, OUTPUT); digitalWrite(relay1_pin, LOW);
  pinMode(relay2_pin, OUTPUT); digitalWrite(relay2_pin, LOW);
  pinMode(relay3_pin, OUTPUT); digitalWrite(relay3_pin, LOW);
  pinMode(relay4_pin, OUTPUT); digitalWrite(relay4_pin, LOW);

  pinMode(button1_pin, INPUT_PULLUP);
  pinMode(button2_pin, INPUT_PULLUP);
  pinMode(button3_pin, INPUT_PULLUP);
  pinMode(button4_pin, INPUT_PULLUP);

  pinMode(shutter_up_pin,   OUTPUT); digitalWrite(shutter_up_pin,   LOW);
  pinMode(shutter_down_pin, OUTPUT); digitalWrite(shutter_down_pin, LOW);

  pinMode(pir_salon_pin, INPUT);

  WiFi.begin(ssid, password);
  lcd.clear();
  lcd.print("WiFi...");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi OK: " + WiFi.localIP().toString());

  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
  reconnect();

  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("Home Automation");
  lcd.setCursor(0, 1); lcd.print("Pret!");

  lastActivityTime = millis();
}

void loop() {
  if (!client.connected()) reconnect();
  client.loop();

  bool buttonPressed = false;

  if (digitalRead(button1_pin) == LOW) {
    delay(200);
    control_relay(1, !relay_state[1]);
    autoLightOn = false;
    buttonPressed = true;
  }
  if (digitalRead(button2_pin) == LOW) {
    delay(200);
    control_relay(2, !relay_state[2]);
    buttonPressed = true;
  }
  if (digitalRead(button3_pin) == LOW) {
    delay(200);
    control_relay(3, !relay_state[3]);
    buttonPressed = true;
  }
  if (digitalRead(button4_pin) == LOW) {
    delay(200);
    control_relay(4, !relay_state[4]);
    buttonPressed = true;
  }

  checkMotion();
  updateShutter();

  if (buttonPressed) lastActivityTime = millis();

  if (millis() - lastActivityTime > NO_ACTIVITY_TIMEOUT_MS
      && shutter_position == shutter_target) {
    lcd.clear();
    lcd.setCursor(0, 0); lcd.print("Mode economie");
    lcd.setCursor(0, 1); lcd.print("Light Sleep 5s");
    Serial.println("Light Sleep active");

    esp_sleep_enable_timer_wakeup(5000000ULL);
    esp_light_sleep_start();

    Serial.println("Reveil");
    lastActivityTime = millis();

    lcd.clear();
    lcd.setCursor(0, 0); lcd.print("Home Automation");
    lcd.setCursor(0, 1); lcd.print("Pret!");
  }

  delay(SLEEP_BETWEEN_LOOPS_MS);
}
