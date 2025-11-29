#include <GxEPD.h>
#include <GxFont_GFX.h>

/**
 * Basic Write Example code for InfluxDBClient library for Arduino
 * Data can be immediately seen in a InfluxDB UI: wifi_status measurement
 * Enter WiFi and InfluxDB parameters below
 *
 * Measures signal level of the actually connected WiFi network
 * This example supports only InfluxDB running from unsecure (http://...)
 * For secure (https://...) or Influx Cloud 2 use SecureWrite example

    Grafana Cloud configuração Datasource Influx Cloud:
    https://docs.influxdata.com/influxdb/cloud/tools/grafana/#configure-grafana-to-use-flux

  ESP32_InlfuxDB_Franzininho_demo.ino
  by Marcelo Campos - Garoa Hacker Clube baseado no exemplo citado acima
  Rev. 0 Jun2025
  Rev. 1 Nov2025
  
 **/

#define INFLUXDB_CLIENT_DEBUG_ENABLE  // eu habilitei \o/

// #define LED_BUILTIN 2  // ESP32 Dev Module
#define LED_BUILTIN 21    // Franzininho WIFI Led Azul
#define BOTAO_1 7         // Pino do Botão 1

#if defined(ESP32)
  #include <WiFiMulti.h>
  WiFiMulti wifiMulti;
  #define DEVICE "FRANZININHO"
#elif defined(ESP8266)
  #include <ESP8266WiFiMulti.h>
  ESP8266WiFiMulti wifiMulti;
  #define DEVICE "ESP8266"
#endif

#include <InfluxDbClient.h>
#include <InfluxDbCloud.h>
#include "CredenciaisWiFi.h"  
#include <esp_wifi.h>
#include "OneWire.h"
#include "DallasTemperature.h"

// no arq. Credenciais.h :
//#define INFLUXDB_URL ""
//#define INFLUXDB_TOKEN ""
//#define INFLUXDB_ORG ""
//#define INFLUXDB_BUCKET ""

// Time zone info
#define TZ_INFO "UTC-3"

#define INFLUXDB_DB_NAME "host_local" // InfluxDB v1 database name 
unsigned int INFLUXDB_URL_PORT = 8086; 

InfluxDBClient client(INFLUXDB_URL, INFLUXDB_ORG, INFLUXDB_BUCKET, INFLUXDB_TOKEN , InfluxDbCloud2CACert);
  
Point sensor("wifi_status");          // Influx Data point

#define ONE_WIRE_BUS 15               // Sensor Temperatura DS18b20
#define DEVICE_NOT_GATHERED_C -142
OneWire oneWire(ONE_WIRE_BUS);          
DallasTemperature sensors(&oneWire);

const int analogInPin = 10;           // Franzininho compartilhado com TFT_DC / J19
int button_1_Pressed = 0;

void readMacAddress(){
  uint8_t baseMac[6];
  esp_err_t ret = esp_wifi_get_mac(WIFI_IF_STA, baseMac);
  if (ret == ESP_OK) {
    Serial.printf("%02x:%02x:%02x:%02x:%02x:%02x\n",
                  baseMac[0], baseMac[1], baseMac[2],
                  baseMac[3], baseMac[4], baseMac[5]);
  } else {
    Serial.println("Failed to read MAC address");
  }
}

void setup() 
{
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(analogInPin, INPUT);
  pinMode(BOTAO_1, INPUT_PULLUP);

  digitalWrite(LED_BUILTIN, HIGH);
  
  Serial.begin(115200);

  sensors.begin();
  
  readMacAddress();

  oled_setup(); 

  Serial.println("[ Setp ] Connecting to WiFi");
  WiFi.mode(WIFI_STA);
  wifiMulti.addAP(WIFI_SSID, WIFI_PASSWORD);
  wifiMulti.addAP(WIFI_SSID2, WIFI_PASSWORD2);
  
  while (wifiMulti.run() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
    digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
  }
  Serial.println();
  digitalWrite(LED_BUILTIN, HIGH);

    timeSync(TZ_INFO, "pool.ntp.org", "time.nis.gov");
  
  
    // Check server connection
    if (client.validateConnection()) {
      Serial.print("Connected to InfluxDB: ");
      Serial.println(client.getServerUrl());
    } else {
      Serial.print("InfluxDB connection failed: ");
      Serial.println(client.getLastErrorMessage());
    }

  sensor.addTag("device", DEVICE);  // Add constant tags - only once
  sensor.addTag("SSID", WiFi.SSID());

  if (client.validateConnection()) // Check server connection
  {
    Serial.print("Connected to InfluxDB: ");
    Serial.println(client.getServerUrl());
  } 
  else 
  {
    Serial.print("[ Setp ] InfluxDB connection failed: ");
    Serial.println(client.getLastErrorMessage());
  }
}

void loop() 
{
  float tempC = DEVICE_NOT_GATHERED_C;
  long t_tick_led = 0; 
  long t_tick = 0;

  while(true)
  {
    if(tempC == DEVICE_NOT_GATHERED_C) 
    {
      Serial.println("[ Temp ] Lendo sensor Temperatura ...");
      sensors.requestTemperatures();        //  Blockante !
      tempC = readTempSensor();
    } 

    if(millis() - t_tick >= 5000)    
    {
      t_tick = millis();

      sendInfluxDbDp(tempC);  
      tempC = DEVICE_NOT_GATHERED_C;  
    }

    if(millis() - t_tick_led >= 1000)
    {
      digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
      t_tick_led = millis();
    }

    getButtonPress(); 

    // oled_loop();
    
    yield();
  }

}


void getButtonPress()
{
  if(button_1_Pressed == 0 && digitalRead(BOTAO_1) == LOW)
  {
    button_1_Pressed = 1;
    Serial.println("[ Info ] Botao 1 Pressionado");
  }
    
} 

float readAnalog(int pin)
{
  return analogRead(pin) * 0.0008059  ;  
}

float readTempSensor()
{
  float tempC = sensors.getTempCByIndex(0);

  if (tempC != DEVICE_DISCONNECTED_C)
  {
    Serial.print("[ Temp ] Temperature for the device 1 (index 0) is: ");
    Serial.println(tempC);
  }
  else
  {
    Serial.println("[ Temp ] Error: Could not read temperature data");
  }

  return tempC;
}

void sendInfluxDbDp(float deviceTempVal)
{
  sensor.clearFields();                 // Store measured value into point
  
  sensor.addField("rssi", WiFi.RSSI()); // Report RSSI of currently connected network
  sensor.addField("temp", deviceTempVal);
  sensor.addField("analog", readAnalog(analogInPin));
  sensor.addField("button_1", button_1_Pressed); 

  Serial.print("[ Infx ] Writing: ");   // Print what are we exactly writing
  Serial.println(client.pointToLineProtocol(sensor));
  
  if (wifiMulti.run() != WL_CONNECTED)  // If no Wifi signal, try to reconnect it 
  {
    Serial.println("[ Infx ] Wifi connection lost");
  }
  
  if (!client.writePoint(sensor))       // Write point
  {
    Serial.print("[ Infx ] InfluxDB write failed: ");
    Serial.println(client.getLastErrorMessage());
  }

  button_1_Pressed = 0; // recicla
}
