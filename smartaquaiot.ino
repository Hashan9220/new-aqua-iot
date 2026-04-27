
#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <ESP32Servo.h>

/************ WIFI ************/
// #define WIFI_SSID "SLT-Fiber-8078"
// #define WIFI_PASSWORD "922032130"

#define WIFI_SSID "Dialog 4G 962"
#define WIFI_PASSWORD "Fdd79AED"

/************ FIREBASE ************/
#define API_KEY       "AIzaSyCmnEFjNdzB0ApME4Y0csa4Scyka8wT2NQ"
#define DATABASE_URL  "https://smartaquaproject-default-rtdb.asia-southeast1.firebasedatabase.app/"
#define USER_EMAIL    "hashansaminda21@gmail.com"
#define USER_PASSWORD "922032130"

/************ PINS ************/
#define ONE_WIRE_BUS 4
#define PH_PIN       34

#define TRIG_PIN 5
#define ECHO_PIN 18

#define GREEN_LED 2
#define RED_LED   15

#define RELAY_01 23
#define SERVO_PIN 13

/************ WATER LEVEL ************/
#define WATER_LOW_LEVEL   20
#define WATER_FULL_LEVEL  10

/************ OBJECTS ************/
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature tempSensor(&oneWire);
Servo feedServo;

/************ VARIABLES ************/
float temperatureC = 0;
float pHValue = 0;
float distanceValue = 0;

unsigned long lastFirebaseSend = 0;
unsigned long lastFeedCheck = 0;
unsigned long lastDistanceCheck = 0;
unsigned long feedStartTime = 0;

const unsigned long firebaseInterval = 5000;
const unsigned long feedInterval = 3000;
const unsigned long distanceInterval = 500;

bool feeding = false;
bool pumpState = false;

/************ pH ************/
float calibration_value = 21.34;
int buffer_arr[10];

/************ SETUP ************/
void setup() {
  Serial.begin(115200);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  pinMode(RELAY_01, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);

  digitalWrite(RELAY_01, HIGH); // Relay OFF

  feedServo.attach(SERVO_PIN);
  feedServo.write(0);

  tempSensor.begin();

  /******** WIFI ********/
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting WiFi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
     digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, HIGH);
  }

  Serial.println("\nConnected!");
  Serial.println(WiFi.localIP());

digitalWrite(GREEN_LED, HIGH);
digitalWrite(RED_LED, LOW);
  /******** FIREBASE ********/
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;

  auth.user.email = USER_EMAIL;
  auth.user.password = USER_PASSWORD;

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  Serial.println("Firebase Initialized");
}

/************ DISTANCE ************/
float getDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);

  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 30000);
  return duration * 0.034 / 2;
}

/************ PH ************/
float readPH() {
  for (int i = 0; i < 10; i++) {
    buffer_arr[i] = analogRead(PH_PIN);
    delayMicroseconds(3000);
  }

  for (int i = 0; i < 9; i++) {
    for (int j = i + 1; j < 10; j++) {
      if (buffer_arr[i] > buffer_arr[j]) {
        int temp = buffer_arr[i];
        buffer_arr[i] = buffer_arr[j];
        buffer_arr[j] = temp;
      }
    }
  }

  unsigned long avg = 0;
  for (int i = 2; i < 8; i++) avg += buffer_arr[i];

  float voltage = (float)avg * 3.3 / 4095 / 6;
  return -5.70 * voltage + calibration_value;
}

/************ LOOP ************/
void loop() {
  unsigned long now = millis();

  /******** DISTANCE ********/
  if (now - lastDistanceCheck > distanceInterval) {
    lastDistanceCheck = now;
    distanceValue = getDistance();
  }

  /******** WATER CONTROL ********/
  if (distanceValue > WATER_LOW_LEVEL && !pumpState) {
    digitalWrite(RELAY_01, LOW);  // Pump ON
    pumpState = true;
  }

  if (distanceValue < WATER_FULL_LEVEL && pumpState) {
    digitalWrite(RELAY_01, HIGH); // Pump OFF
    pumpState = false;
  }

  /******** FIREBASE ********/
  if (now - lastFirebaseSend > firebaseInterval && Firebase.ready()) {
    lastFirebaseSend = now;

    tempSensor.requestTemperatures();
    temperatureC = tempSensor.getTempCByIndex(0);
    pHValue = readPH();

    FirebaseJson json;
    json.set("Temperature", temperatureC);
    json.set("PH", pHValue);
    json.set("Distance", distanceValue);
    json.set("Pump", pumpState);

    Firebase.RTDB.updateNode(&fbdo, "/AQ-001", &json);

    Serial.println("Data Sent to Firebase");
  }

  /******** FEED CONTROL ********/
  if (now - lastFeedCheck > feedInterval && Firebase.ready()) {
    lastFeedCheck = now;

    if (Firebase.RTDB.getString(&fbdo, "/AQ-001/feed")) {

      if (fbdo.stringData() == "1") {

        feedServo.write(90);
        feeding = true;
        feedStartTime = now;

        Firebase.RTDB.setString(&fbdo, "/AQ-001/feed", "0");

        Serial.println("Feed Triggered");
      }
    }
  }

  /******** SERVO RESET ********/
  if (feeding && now - feedStartTime > 300) {
    feedServo.write(0);
    feeding = false;

    Serial.println("Feed Done");
  }
}