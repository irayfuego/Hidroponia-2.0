#include <WiFi.h>
#include <ESPmDNS.h>
#include <WiFiUdp.h>
#include <ArduinoOTA.h>
extern "C" {
  #include "freertos/FreeRTOS.h"
  #include "freertos/timers.h"
}
#include <AsyncMqttClient.h>
#include <ArduinoJson.h>

#include <BH1750.h> 


const char* ssid = "AMARBA_1";
const char* password = "Travelguide0";


// MQTT Broker IP address
#define MQTT_HOST IPAddress(192, 168, 1, 14)
//#define MQTT_HOST "mqtt.iotindustries.sk"
//#define MQTT_HOST "homeassistant.local" 

#define MQTT_PORT 1883
const char* MQTT_USER = "ControlLED";
const char* MQTT_PASSWORD = "mqtt"; 

AsyncMqttClient mqttClient;
TimerHandle_t mqttReconnectTimer;
TimerHandle_t wifiReconnectTimer;

long lastReconnectAttempt = 0;




//Display timing and refresh configuration
long MQTTPreviousMillis = 0;                  //variables for delayed broacasting of EC
long MQTTTime = 10000;                        //     "
long MQTTCurrentMillis;                       //     "
long LuxPreviousMillis = 300;                 //variables for delayed reading of Ligh meter
long LuxTime = 5000;                          //     "
long LuxCurrentMillis;                        //     "

//JSON to store values to send over MQTT
DynamicJsonDocument WebData(200);
String DataJSONWeb ="";
StaticJsonDocument<200> JSONReceived;


// ---------------------- SPECIFIC DEFINITIONS FOR SENSORS IN THIS PROJECT -----------------------------------

// Declaring Pins
int BlueChannelPin = 13;          //pin for blue channel LED regulation
int RedChannelPin = 15;            //pin for red channel LED regulation

// Sensor Data Variables
byte VarBlueChannel = 0;          //Percentage of Blue LED channel Output
byte VarRedChannel = 0;           //Percentage of Red LED channel Output

// setting PWM properties for LED control
const int freq = 2000;                                //PWM Hertz
const int ledChannelBlue = 0;
const int ledChannelRed = 1;
const int resolution = 8;                            //Resolution 8, 10, 12, 15. 


// ------------------------------------------------------------------------------------------


// ------------ SENSORS & ACTUATORS MANAGEMENT ----------------------




//LED lamp (Blue/Red) channels setup

void  LightChannelsSetup()  
{
  
  pinMode(BlueChannelPin,OUTPUT);
  pinMode(RedChannelPin,OUTPUT);

  ledcSetup(ledChannelBlue, freq, resolution); // configure LED PWM functionalitites
  ledcSetup(ledChannelRed, freq, resolution); // configure LED PWM functionalitites
  
  ledcAttachPin(BlueChannelPin, ledChannelBlue); // attach the channel to the port to be controlled
  ledcAttachPin(RedChannelPin, ledChannelRed);

  ledcWrite(ledChannelBlue, round(VarBlueChannel*2.55));
  ledcWrite(ledChannelRed, round(VarRedChannel*2.55));  
  
}

//------------- END OF SENSORS & ACTUATORS MANAGEMENT ----------------------





// ------------- FUNCTIONS ----------------


void connectToMqtt() {
  Serial.println("Connecting to MQTT...");
  mqttClient.connect();
}



void WifiSetup ()
{
  Serial.println("Booting");

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password); //begin WiFi connection
  Serial.println("");

  // Wait for connection
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("");
  Serial.print("Connected to ");
  Serial.println(ssid);
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

}

void WiFiEvent(WiFiEvent_t event) {
  Serial.printf("[WiFi-event] event: %d\n", event);
  switch(event) {
    case SYSTEM_EVENT_STA_GOT_IP:
      Serial.println("");
      Serial.print("Connected to ");
      Serial.println(ssid);
      Serial.print("IP address: ");
      Serial.println(WiFi.localIP());
      connectToMqtt();
      break;
    case SYSTEM_EVENT_STA_DISCONNECTED:
      Serial.println("WiFi lost connection");
      xTimerStop(mqttReconnectTimer, 0); // ensure we don't reconnect to MQTT while reconnecting to Wi-Fi
      xTimerStart(wifiReconnectTimer, 0);
      break;
  }
}


void SerialSetup()
{
  // Initialize Serial port

  Serial.begin(115200);

  //Set timers for MQTT connection timeouts
  
  mqttReconnectTimer = xTimerCreate("mqttTimer", pdMS_TO_TICKS(2000), pdFALSE, (void*)0, reinterpret_cast<TimerCallbackFunction_t>(connectToMqtt));
  wifiReconnectTimer = xTimerCreate("wifiTimer", pdMS_TO_TICKS(2000), pdFALSE, (void*)0, reinterpret_cast<TimerCallbackFunction_t>(WifiSetup));

  WiFi.onEvent(WiFiEvent);
  
}




void OTASetup()
{


  // Port defaults to 3232
  // ArduinoOTA.setPort(3232);

  // Hostname defaults to esp3232-[MAC]
  ArduinoOTA.setHostname("ESP32_Control_LED");

  // No authentication by default
  // ArduinoOTA.setPassword("admin");

  // Password can be set with it's md5 value as well
  // MD5(admin) = 21232f297a57a5a743894a0e4a801fc3
  // ArduinoOTA.setPasswordHash("21232f297a57a5a743894a0e4a801fc3");

  ArduinoOTA
    .onStart([]() {
      String type;
      if (ArduinoOTA.getCommand() == U_FLASH)
        type = "sketch";
      else // U_SPIFFS
        type = "filesystem";

      // NOTE: if updating SPIFFS this would be the place to unmount SPIFFS using SPIFFS.end()
      Serial.println("Start updating " + type);
    })
    .onEnd([]() {
      Serial.println("\nEnd");
    })
    .onProgress([](unsigned int progress, unsigned int total) {
      Serial.printf("Progress: %u%%\r", (progress / (total / 100)));
    })
    .onError([](ota_error_t error) {
      Serial.printf("Error[%u]: ", error);
      if (error == OTA_AUTH_ERROR) Serial.println("Auth Failed");
      else if (error == OTA_BEGIN_ERROR) Serial.println("Begin Failed");
      else if (error == OTA_CONNECT_ERROR) Serial.println("Connect Failed");
      else if (error == OTA_RECEIVE_ERROR) Serial.println("Receive Failed");
      else if (error == OTA_END_ERROR) Serial.println("End Failed");
    });

  ArduinoOTA.begin();


    
}


void CreateWebJson()
{
      
  WebData["BlueLED"] = VarBlueChannel;
  WebData["RedLED"] = VarRedChannel;
  //WebData["Light"] = lux;

  DataJSONWeb="";
  serializeJson(WebData, DataJSONWeb);  
  
}


void SendMQTTMessage ()
{
    char tempJsonString[1500];
    char tempString[8];
          
    CreateWebJson();
    DataJSONWeb.toCharArray(tempJsonString, 1500);
    mqttClient.publish("ControlLight/broadcast", 2, true, tempJsonString);
}


void ParseJSONMessage (char* JSONMQTTMessage)
{

   JSONReceived="";
   DeserializationError errorDes = deserializeJson(JSONReceived, JSONMQTTMessage);
    if (errorDes) {
        Serial.print(F("deserializeJson() failed with code "));
        Serial.println(errorDes.f_str());
        return;
    }
    else
    {
        VarBlueChannel = JSONReceived["BlueLED"];
        VarRedChannel = JSONReceived["RedLED"];

        dacWrite(25, round(VarRedChannel*2.55));

        ledcWrite(ledChannelBlue, round(VarBlueChannel*2.55));
        ledcWrite(ledChannelRed, round(VarRedChannel*2.55)); 

        Serial.print("BlueLED: ");
        Serial.println(VarBlueChannel);
        Serial.print("RedLED: ");
        Serial.println(VarRedChannel);

        SendMQTTMessage (); // Confirm new intensity values 
    } 

}



void MQTTBoardcast ()

{
 
  MQTTCurrentMillis = millis();
  
  if (MQTTCurrentMillis - MQTTPreviousMillis > MQTTTime)
  {
    MQTTPreviousMillis = MQTTCurrentMillis; 
    SendMQTTMessage ();
    
  }
}

void onMqttConnect(bool sessionPresent) {
  Serial.println("Connected to MQTT.");
  Serial.print("Session present: ");
  Serial.println(sessionPresent);
  uint16_t packetIdSub = mqttClient.subscribe("ControlLight/update", 2);
  Serial.print("Subscribing at QoS 2, packetId: ");
  Serial.println(packetIdSub);
}

void onMqttDisconnect(AsyncMqttClientDisconnectReason reason) {
  Serial.println("Disconnected from MQTT.");

  if (WiFi.isConnected()) {
    xTimerStart(mqttReconnectTimer, 0);
  }
}

void onMqttSubscribe(uint16_t packetId, uint8_t qos) {
  Serial.println("Subscribe acknowledged.");
  Serial.print("  packetId: ");
  Serial.println(packetId);
  Serial.print("  qos: ");
  Serial.println(qos);
}

void onMqttUnsubscribe(uint16_t packetId) {
  Serial.println("Unsubscribe acknowledged.");
  Serial.print("  packetId: ");
  Serial.println(packetId);
}

void onMqttMessage(char* topic, char* payload, AsyncMqttClientMessageProperties properties, size_t len, size_t index, size_t total) {
  Serial.println("Publish received.");
  Serial.print("  topic: ");
  Serial.println(topic);
  Serial.print("  qos: ");
  Serial.println(properties.qos);
  Serial.print("  dup: ");
  Serial.println(properties.dup);
  Serial.print("  retain: ");
  Serial.println(properties.retain);
  Serial.print("  len: ");
  Serial.println(len);
  Serial.print("  index: ");
  Serial.println(index);
  Serial.print("  total: ");
  Serial.println(total);
  Serial.print("  payload: ");
  Serial.println(payload);

  ParseJSONMessage (payload);


}

void onMqttPublish(uint16_t packetId) {
//0

}


void MQTTSetup()
{
    mqttClient.onConnect(onMqttConnect);
    mqttClient.onDisconnect(onMqttDisconnect);
    mqttClient.onSubscribe(onMqttSubscribe);
    mqttClient.onUnsubscribe(onMqttUnsubscribe);
    mqttClient.onMessage(onMqttMessage);
    mqttClient.onPublish(onMqttPublish);
    mqttClient.setServer(MQTT_HOST, MQTT_PORT);
    mqttClient.setCredentials(MQTT_USER, MQTT_PASSWORD); 
  
}






void setup() {

  SerialSetup();
  MQTTSetup();                 //Configure MQTT broker  
  WifiSetup();                 // Start a Wi-Fi access point, and try to connect 
  OTASetup();                  //Start Over The Air updater service
  LightChannelsSetup();        //Initialises LED lamp channels

}


void loop() {
  ArduinoOTA.handle();
  MQTTBoardcast ();
}