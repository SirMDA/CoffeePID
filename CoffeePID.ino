/*   _____       __  __          _____ _____ _____  
 *  / ____|     / _|/ _|        |  __ \_   _|  __ \ 
 * | |     ___ | |_| |_ ___  ___| |__) || | | |  | |
 * | |    / _ \|  _|  _/ _ \/ _ \  ___/ | | | |  | |
 * | |___| (_) | | | ||  __/  __/ |    _| |_| |__| |
 *  \_____\___/|_| |_| \___|\___|_|   |_____|_____/ 
 * 
 * A user-friendly IoT temperature regulator for your
 * coffee machine. This setup is based on:
 * - an ESP8266 microcontroller board
 * - MAX31865 with a PT1000 thermo element
 * - an SSR-25DA relay (pin variable "relayPin")
 * - an 3,3 V power supply for the esp
 * 
 * Author   : @1024kilobyte
 * Version  : 1.1
 */

// wifi stuff
#include <ESP8266WiFi.h>
#include "wifinetwork.h"

// temp history for the chart in the web interface
#include "temphistory.h"

// webserver component
#include <ESP8266WebServer.h>

// mdns component
#include <ESP8266mDNS.h>

// updates via wifi - only available with a password, which is defined as
// OTA_PASSWORD in the file "ota_password.h". This file is not part of the
// repository, the script "flash.sh" creates it with a random password.
#if __has_include("ota_password.h")
#include "ota_password.h"
#endif

#ifdef OTA_PASSWORD
#include <ArduinoOTA.h>
#endif

// JSON library
#include <ArduinoJson.h>

// LittleFS
#include <LittleFS.h>
// MAX31865 library
#include <Adafruit_MAX31865.h>

// pt1000 constants
#define PT1000_RNOM     1000.0
#define PT1000_RREF     4300.0

// standby 30 minutes after power on or after the last wake up
#define STANDBY_TIMEOUT 1800000

// maximum age of the last valid temperature reading (in ms), the heater
// stays off as long as there is no reading younger than this
#define SENSOR_TIMEOUT  1000

// declare webserver instance
ESP8266WebServer server(80);

// hardware pinout
int relayPin = 0; // D3

int maxCLK = 14; // D5 
int maxSDO = 12; // D6
int maxSDI = 13; // D7
int maxCS = 4;   // D2

// declare max31865 instance
Adafruit_MAX31865 ptThermo = Adafruit_MAX31865(maxCS, maxSDI, maxSDO, maxCLK);

// internal state variables
bool isHeating = false;
bool isStandby = false;

// start of the standby timer, set again on wake up
unsigned long standby_timer_start = 0;

// configuration values
String global_preferred_wifi_mode;
String global_wifi_client_ssid, global_wifi_client_password, global_wifi_ap_ssid, global_wifi_ap_password;
float global_target_temp, global_current_temp;

// temp history buffer
float temp_history[5];
int current_history_index = 0;

// loop control timestamps
unsigned long measure_time = 0;
unsigned long next_action_time = 0;

// temp history - filled every HISTORY_INTERVAL ms, starting at the end of setup
TempHistory tempHistory;
unsigned long history_start_time = 0;
unsigned long next_history_time = 0;

// sensor watchdog - timestamp of the last valid temp reading
unsigned long last_valid_temp_time = 0;
bool hasFreshTemp = false;

// *********
// * SETUP *
// *********
void setup() {
  // put your setup code here, to run once:
  Serial.begin(115200);
  Serial.println();

  // set hostname
  WiFi.hostname("CoffeePID");

  // read config from file system to global variables
  readConfig();

  Serial.println("* Configuration");
  Serial.println("  Preferred Wifi Mode: " + global_preferred_wifi_mode);
  Serial.println("  WiFi AP | SSID: " + global_wifi_ap_ssid + " | Length: " + global_wifi_ap_ssid.length());
  Serial.println("  Password: " + global_wifi_ap_password + " | Length: " + global_wifi_ap_password.length());
  Serial.println("  WiFi Client | SSID: " + global_wifi_client_ssid + " | Length: " + global_wifi_client_ssid.length());
  Serial.println("  Password: " + global_wifi_client_password + " | Length: " + global_wifi_client_password.length());
  Serial.println("  Brewing Temp: " + String(global_target_temp));

  if (global_preferred_wifi_mode == "client") {
    if (global_wifi_client_ssid.length() > 0 && global_wifi_client_password.length() > 0) {
      // Wifi client mode
      WiFi.mode(WIFI_STA);
      WiFi.begin(global_wifi_client_ssid, global_wifi_client_password);
      Serial.print("* Connecting to \"" + global_wifi_client_ssid + "\" ");
  
      int waitCounter = 0;
  
      while (WiFi.status() != WL_CONNECTED) {
        // ~20 seconds later -> maybe the credentials are wrong, lets delete them
        if (waitCounter == 40) {
          Serial.println("X Could not connect using given credentials");
          Serial.println("X Resetting values and restarting in accesspoint mode...");

          // reset wifi client config
          global_preferred_wifi_mode = "ap";
          global_wifi_client_ssid = "";
          global_wifi_client_password = "";
          writeConfig();
          
          // be sure everything is written and now reboot
          delay(500);
          ESP.restart();
        }
  
        // this yields for 500ms, more than enough for the wifi to work
        delay(500);
        
        Serial.print(".");
        waitCounter++;
      }
    
      Serial.println(" Connected (IP: " + WiFi.localIP().toString() + ")");
    } else {
      // reset wifi mode
      Serial.println("X Invalid credentials");
      Serial.println("X Resetting values and restarting in accesspoint mode...");
      
      global_wifi_client_ssid = "";
      global_wifi_client_password = "";
      global_preferred_wifi_mode = "ap";
      writeConfig();

      // be sure everything is written and now reboot
      delay(500);
      ESP.restart();
    }
  } else {
    // set default values
    if (global_preferred_wifi_mode != "ap") {
      global_preferred_wifi_mode = "ap";
      writeConfig();
    }

    if (global_wifi_ap_ssid.length() == 0) {
      global_wifi_ap_ssid = "CoffeePID";
      global_wifi_ap_password = "coffeepid";
      writeConfig();
    }
    
    // access point mode
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(global_wifi_ap_ssid, global_wifi_ap_password);
    Serial.println("* Started accesspoint \"" + global_wifi_ap_ssid +"\" with password \"" + global_wifi_ap_password + "\"");
  }

  // setup mDNS to be reachable by name
  if (!MDNS.begin("coffeepid")) {
    Serial.println("X Error setting up mDNS responder!");
  } else {
    Serial.println("* mDNS responder started");
  }

  // configure and start webserver
  // register root
  server.on("/", handleRoot);

  // register ajax endpoints
  server.on("/ajax_get_temp", getTemp);
  server.on("/ajax_get_settings", getConfig);
  server.on("/ajax_set_settings", setConfig);

  server.on("/ajax_get_wifis", getWifis);

  // wake up from standby
  server.on("/ajax_set_standby", setStandby);

#ifdef OTA_PASSWORD
  // update of a single file of the web interface, the password is sent as a header
  server.collectHeaders("X-Update-Password");

  server.on("/ajax_upload_file", HTTP_POST, uploadFileFinished, uploadFileChunk);
#endif

  // temp history, for the chart and as a csv download
  server.on("/ajax_get_history", getHistory);
  server.on("/history.csv", getHistoryCsv);

  // all other routes and ressources
  server.onNotFound(handleWebRequests);
  
  server.begin();

  Serial.println("* webserver started");

  // add service to mDNS service discovery
  MDNS.addService("http", "tcp", 80);

#ifdef OTA_PASSWORD
  // update of the sketch via wifi, the heater stays off during the update
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() {
    Serial.println("Update via wifi started, machine going into standby.");

    goIntoStandBy();
  });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.println("Update via wifi failed, error " + String(error));
  });

  // mDNS is already running
  ArduinoOTA.begin(false);

  Serial.println("* update via wifi enabled");
#endif

  // init relay pin
  pinMode(relayPin, OUTPUT);
  digitalWrite(relayPin, LOW);

  // init MAX31865 controller
  ptThermo.begin(MAX31865_2WIRE);

  // finished
  Serial.println("********************************");
  Serial.println("* CoffeePID is up and running! *");
  Serial.println("********************************");

  // start recording the temp history from now on
  history_start_time = millis();
  next_history_time = history_start_time;

  // boot time - this should be the last line in setup
  unsigned long bootTime = millis();
  Serial.println("* boot completed after " + String(bootTime / 1000.0) + " seconds");
}

// *************
// * MAIN LOOP *
// *************
void loop() {
  // ************
  // TEMP READING - updates the temp value
  // ************
  unsigned long current_time = millis();

  if (current_time >= measure_time) {
    // check and print any faults
    // only read the fault status - by default newer versions of the library
    // run a fault detection cycle here, which is not made for this 2 wire setup
    uint8_t fault = ptThermo.readFault(MAX31865_FAULT_NONE);
    if (fault) {
      // it seems switching the pump during heating may trigger voltage fault
      if (fault & MAX31865_FAULT_OVUV) {
        Serial.println("Under/Over voltage"); 
      } else {
        // deactivate on temp reading error
        if (!isStandby) {
          Serial.println("Temperature reading error, machine going into standby.");
      
          goIntoStandBy();
        }
        
        Serial.print("Fault 0x"); Serial.println(fault, HEX);
        if (fault & MAX31865_FAULT_HIGHTHRESH) {
          Serial.println("RTD High Threshold"); 
        }
        if (fault & MAX31865_FAULT_LOWTHRESH) {
          Serial.println("RTD Low Threshold"); 
        }
        if (fault & MAX31865_FAULT_REFINLOW) {
          Serial.println("REFIN- > 0.85 x Bias"); 
        }
        if (fault & MAX31865_FAULT_REFINHIGH) {
          Serial.println("REFIN- < 0.85 x Bias - FORCE- open"); 
        }
        if (fault & MAX31865_FAULT_RTDINLOW) {
          Serial.println("RTDIN- < 0.85 x Bias - FORCE- open"); 
        } 
      }
      
      ptThermo.clearFault();
    } else {
      // get temperature
      global_current_temp = ptThermo.temperature(PT1000_RNOM, PT1000_RREF);

      if (hasFreshTemp) {
        // save value in "ring buffer"
        temp_history[current_history_index] = global_current_temp;
        current_history_index = current_history_index + 1;
        current_history_index = current_history_index % 5;
      } else {
        // first reading after boot or a sensor outage, the old history
        // would give a wrong incline, so restart it with the current value
        for (int i = 0; i < 5; i++) {
          temp_history[i] = global_current_temp;
        }
      }

      last_valid_temp_time = millis();
      hasFreshTemp = true;

      Serial.println(String(global_current_temp));
    }

    measure_time = millis() + 75;
  }

  // ***************
  // SENSOR WATCHDOG - never heat without a recent valid temperature
  // ***************
  // a single ignored fault (e.g. under/over voltage when the pump switches)
  // only skips one reading, but if the readings stay away, the control and
  // the overheating protection would work with an outdated temperature
  if (hasFreshTemp && millis() - last_valid_temp_time > SENSOR_TIMEOUT) {
    hasFreshTemp = false;

    Serial.println("No valid temperature reading, heater locked.");

    if (isHeating) {
      isHeating = false;
      digitalWrite(relayPin, LOW);

      next_action_time = millis() + 5000;
    }
  }

  // **********************
  // OVERHEATING PROTECTION - don't heat past target temp + 3°C or 130°C
  // **********************
  if ((global_current_temp > 130 || global_current_temp > (global_target_temp + 3.0)) && isHeating) {
    isHeating = false;
    digitalWrite(relayPin, LOW);

    Serial.println("Over temperature protection active");
    next_action_time = millis() + 5000;
  }
  
  // *******
  // STANDBY - STANDBY_TIMEOUT (in ms) after power on or the last wake up
  // *******
  if (!isStandby && millis() - standby_timer_start > STANDBY_TIMEOUT) {
    Serial.println("Maximum power on timer elapsed, machine going into standby.");
    
    goIntoStandBy();
  }

  // *******
  // CONTROL
  // *******
  if (hasFreshTemp && millis() > next_action_time) {
    // get temp incline from buffer
    float oldest_history_value, latest_history_value; 

    if (current_history_index == 0) {
      latest_history_value = temp_history[4];
    } else {
      latest_history_value = temp_history[current_history_index - 1];
    }

    oldest_history_value = temp_history[current_history_index];

    float delta_temp = latest_history_value - oldest_history_value;

    // finally control the heater
    if (isHeating) {
      isHeating = false;
      digitalWrite(relayPin, LOW);

      // Serial.println(String(global_current_temp) + "°C, switching off");

      // calculate relaxation time 
      int relaxationTime = 5000 + delta_temp * 1000;
      
      next_action_time = millis() + relaxationTime;
    } else {
      float heating_start_delta = global_target_temp - global_current_temp;
      double heating_duration = heating_start_delta * 1100 + delta_temp * -9000;

      // Serial.println("heating for " + String(heating_duration) + " ms");

      // skip heating if duration is negative or too short
      if (heating_duration > 150) {              
        isHeating = true;
        digitalWrite(relayPin, HIGH);
        
        next_action_time = millis() + heating_duration; 
      } else {
        // just don't set the next action time and check again in next loop
      }
    }
  }

  // *******
  // HISTORY - record temp and heater state for the chart
  // *******
  // the loop catches up after a blocking call (e.g. a wifi scan), so the
  // sequence number of a sample always tells the time it belongs to
  while (millis() >= next_history_time) {
    tempHistory.add(global_current_temp, hasFreshTemp, isHeating);

    next_history_time += HISTORY_INTERVAL;
  }

  // *********
  // FAST LOOP - executed with every loop cycle
  // *********
  // help the esp to do its other tasks (wifi connections, aso.)
  delay(0);
  
  // update mdns
  MDNS.update();

#ifdef OTA_PASSWORD
  // handle updates via wifi
  ArduinoOTA.handle();
#endif
  
  // handle webserver requests
  server.handleClient();
}

// ******************
// * HTTP ENDPOINTS *
// ******************
void handleRoot() {
  server.sendHeader("Location", "/app", true);
  server.send(302, "text/plain", "");
}

void handleWebRequests() {
  // check for route
  String ressourceRequest = server.uri();

  LittleFS.begin(); // Filesystem mounten

  String dataFileName;
  String dataType = "text/plain";

  // to have custom routes, we need our own little router
  if (ressourceRequest == "/app") {
    dataFileName = "/www/app.html";
  } else {
    dataFileName = "/www" + ressourceRequest;
  }

  // get file type
  if (dataFileName.endsWith(".svg")) dataType = "image/svg+xml";
  else if (dataFileName.endsWith(".js")) dataType = "application/javascript";
  else if (dataFileName.endsWith(".css")) dataType = "text/css";
  else if (dataFileName.endsWith(".html")) dataType = "text/html";
  else if (dataFileName.endsWith(".jpg") || dataFileName.endsWith(".jpeg")) dataType = "image/jpeg";
  else if (dataFileName.endsWith(".ico")) dataType = "image/x-icon";
  else if (dataFileName.endsWith(".png")) dataType = "image/png";

  // load compressed version off the file if exists - the stream file method will set the content encoding header
  // this should be safe when we ensure that all files are gzipped
  dataFileName = dataFileName + ".gz";

  // set cache header for all files, except for the html file - it references
  // all other files, so a changed web interface would never reach the client
  if (dataType == "text/html") {
    server.sendHeader("Cache-Control", "no-cache");
  } else {
    server.sendHeader("Cache-Control"," max-age=31536000");
  }

  File dataFile = LittleFS.open(dataFileName.c_str(), "r"); // Datei zum lesen öffnen
    
  if (!dataFile) {
    server.send(404, "text/html", "<html><h1>File not found!</h1></html>");
    return;
  }
  
  if (server.streamFile(dataFile, dataType) != dataFile.size()) {
    // nothing we can really do about this...
  } 
    
  dataFile.close();
}

// ******************
// * AJAX ENDPOINTS *
// ******************
void getTemp() {
  server.send(200, "text/plain", String(global_target_temp) + "|" + String(global_current_temp) + "|" + String(isHeating) + "|" + String(millis()) + "|" + String(isStandby) + "|" + String(getStandbyRemaining()));
}

// "standby=false" ends the standby and restarts the standby timer
void setStandby() {
  if (server.arg("standby") == "false" && isStandby) {
    Serial.println("Wake up from standby.");

    wakeUpFromStandBy();
  }

  server.send(202);
}

void getConfig() {
  server.send(200, "text/json", "{ \"preferred_wifi_mode\": \"" + String(global_preferred_wifi_mode) + "\", \"wifi_ap_ssid\": \"" + String(global_wifi_ap_ssid) + "\", \"wifi_ap_password\": \"" + String(global_wifi_ap_password) + "\", \"wifi_client_ssid\": \"" + String(global_wifi_client_ssid) + "\", \"target_temp\": \"" + String(global_target_temp) + "\" }");
}

void setConfig() {
  // check for reboot
  if (server.arg("reboot").length() > 0) {
    bool reboot = server.arg("reboot") == "true";

    if (reboot) {
      Serial.println("reboot");
      server.send(202);

      // wait for the response to be received, else the client 
      // doesn't receive our response and get a disconnect error
      delay(800);
      
      ESP.restart();
    }
  }
  
  // check for changed wifi credentials
  String preferred_wifi_mode = server.arg("preferred_wifi_mode");
  if (preferred_wifi_mode.length() > 0 && preferred_wifi_mode != "null") {
    global_preferred_wifi_mode = preferred_wifi_mode;
  }
  
  String wifi_ap_ssid = server.arg("wifi_ap_ssid");
  String wifi_ap_password = server.arg("wifi_ap_password");
  if (wifi_ap_ssid.length() > 0) {
    global_wifi_ap_ssid = wifi_ap_ssid;
    global_wifi_ap_password = wifi_ap_password;
  }
  
  String wifi_client_ssid = server.arg("wifi_client_ssid");
  String wifi_client_password = server.arg("wifi_client_password");
  if (wifi_client_ssid.length() > 0) {
    global_wifi_client_ssid = wifi_client_ssid;
    global_wifi_client_password = wifi_client_password;
  }

  String target_temp = server.arg("target_temp");
  if (target_temp.length() > 0) {
    global_target_temp = target_temp.toFloat();
  }

  writeConfig();

  server.send(202);
}

void getWifis() {
  byte numSsid = WiFi.scanNetworks();
  WiFiNetwork networks[numSsid];

  // print the network number and name for each network found:
  for (int wifiCounter = 0; wifiCounter < numSsid; wifiCounter++) {
    networks[wifiCounter] = WiFiNetwork(WiFi.SSID(wifiCounter), WiFi.RSSI(wifiCounter), WiFi.channel(wifiCounter), WiFi.encryptionType(wifiCounter));

    Serial.println(WiFi.SSID(wifiCounter) + " " + WiFi.encryptionType(wifiCounter));
  }

  // "quick" sorting - as its around 1 ms in bad conditions, this is just fine
  for (int sortRepeat = 0; sortRepeat < numSsid; sortRepeat++) {
    for (int sortCounter = 0; sortCounter < numSsid-1; sortCounter++) {
      if (networks[sortCounter].RSSI < networks[sortCounter+1].RSSI) {
        WiFiNetwork tmpNetwork = networks[sortCounter];
        networks[sortCounter] = networks[sortCounter+1];
        networks[sortCounter+1] = tmpNetwork;
      }
    } 
  }

  String jsonPayload = "{ \"wifis\":[";

  for (int index = 0; index < numSsid; index++) {
    jsonPayload += "{ \"ssid\": \"" + networks[index].SSID + "\", \"channel\": " + String(networks[index].Channel) + ", \"rssi\": " + String(networks[index].RSSI) + ", \"reception\": \"" + networks[index].Reception + "\", \"encryption\": \"" + networks[index].Encryption + "\"}";
  
    if (index != numSsid-1) {
      jsonPayload += ", ";  
    }
  }

  jsonPayload += "]}";

  server.send(200, "text/json", jsonPayload);
}

// returns the samples starting at the sequence number given as "since",
// one sample per line as "temp in 1/100 °C,heating" - the temp is empty
// if there was no valid reading. The first line describes the response:
// first seq|total samples|interval ms|start ms|uptime ms|target temp|heating|standby
void getHistory() {
  sendHistory(false);
}

// the whole history as a csv file
void getHistoryCsv() {
  sendHistory(true);
}

void sendHistory(bool asCsv) {
  uint32_t total = tempHistory.total();
  uint32_t since = tempHistory.first();

  if (!asCsv && server.arg("since").length() > 0) {
    uint32_t requested = strtoul(server.arg("since").c_str(), NULL, 10);

    // an unknown sequence number (e.g. from before a reboot) gets everything
    if (requested >= since && requested <= total) {
      since = requested;
    }
  }

  // the length is not known upfront, so the response is sent in chunks
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);

  String chunk;
  chunk.reserve(1100);

  if (asCsv) {
    server.sendHeader("Content-Disposition", "attachment; filename=\"coffeepid-history.csv\"");
    server.send(200, "text/csv", "");

    chunk = "uptime_s,temp_c,heating\n";
  } else {
    server.send(200, "text/plain", "");

    chunk = String(since) + "|" + String(total) + "|" + String(HISTORY_INTERVAL) + "|" + String(history_start_time) + "|" + String(millis()) + "|" + String(global_target_temp) + "|" + String(isHeating) + "|" + String(isStandby) + "\n";
  }

  for (uint32_t seq = since; seq < total; seq++) {
    int16_t temp = tempHistory.tempAt(seq);

    if (asCsv) {
      chunk += String((history_start_time + seq * HISTORY_INTERVAL) / 1000.0, 2) + ",";
      if (temp != HISTORY_NO_VALUE) chunk += String(temp / 100.0, 2);
    } else {
      if (temp != HISTORY_NO_VALUE) chunk += String(temp);
    }

    chunk += tempHistory.heatingAt(seq) ? ",1\n" : ",0\n";

    if (chunk.length() > 1000) {
      server.sendContent(chunk);
      chunk = "";
    }
  }

  if (chunk.length() > 0) {
    server.sendContent(chunk);
  }

  // an empty chunk finishes the response
  server.sendContent("");
}

#ifdef OTA_PASSWORD
// ****************
// * FILE UPLOAD  *
// ****************
// Replaces a single file of the web interface, the target is given as "path"
// in the url (e.g. /ajax_upload_file?path=/www/js/app.min.js.gz). Only files
// inside of /www can be written, so the configuration file is out of reach.
File upload_file;
bool upload_succeeded = false;

void uploadFileChunk() {
  HTTPUpload& upload = server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    upload_succeeded = false;

    String path = server.arg("path");

    if (server.header("X-Update-Password") != OTA_PASSWORD || !path.startsWith("/www/") || path.indexOf("..") >= 0) {
      return;
    }

    // writing to the flash blocks the loop, so the heater stays off meanwhile
    if (!isStandby) {
      Serial.println("File upload started, machine going into standby.");

      goIntoStandBy();
    }

    LittleFS.begin();
    upload_file = LittleFS.open(path, "w");
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (upload_file) {
      upload_file.write(upload.buf, upload.currentSize);
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (upload_file) {
      upload_file.close();
      upload_succeeded = true;
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    if (upload_file) {
      upload_file.close();
    }
  }
}

void uploadFileFinished() {
  if (upload_succeeded) {
    upload_succeeded = false;

    server.send(200, "text/plain", "ok");
  } else {
    server.send(403, "text/plain", "upload refused");
  }
}
#endif

// **********
// * HELPER *
// **********
// remaining time (in ms) until the machine goes into standby
unsigned long getStandbyRemaining() {
  unsigned long elapsed = millis() - standby_timer_start;

  if (isStandby || elapsed >= STANDBY_TIMEOUT) return 0;

  return STANDBY_TIMEOUT - elapsed;
}

void wakeUpFromStandBy() {
  isStandby = false;

  // restart the standby timer and let the control continue right away - if
  // the standby was caused by a sensor fault that is still there, the next
  // temp reading will send the machine back into standby
  standby_timer_start = millis();
  next_action_time = millis();
}

void goIntoStandBy() {
  isStandby = true;

  if (isHeating) {
    isHeating = false;
    digitalWrite(relayPin, LOW);
  }

  // stop heating at all
  next_action_time = ULONG_MAX;
}

void readConfig() {
  LittleFS.begin();

  if (LittleFS.exists("/config.json")) {
    File config_file = LittleFS.open("/config.json", "r");

    DynamicJsonDocument doc(512);
    deserializeJson(doc, config_file.readString());
    
    config_file.close();

    global_preferred_wifi_mode = (const char *) doc["preferred_wifi_mode"];
    global_wifi_client_ssid = (const char *) doc["wifi_client_ssid"];
    global_wifi_client_password = (const char *) doc["wifi_client_password"];
    global_wifi_ap_ssid = (const char *) doc["wifi_ap_ssid"];
    global_wifi_ap_password = (const char *) doc["wifi_ap_password"];
    global_target_temp = (float) doc["target_temp"];
  }
}

void writeConfig() {
  DynamicJsonDocument doc(512);
  doc["preferred_wifi_mode"] = global_preferred_wifi_mode;
  doc["wifi_client_ssid"] = global_wifi_client_ssid;
  doc["wifi_client_password"] = global_wifi_client_password;
  doc["wifi_ap_ssid"] = global_wifi_ap_ssid;
  doc["wifi_ap_password"] = global_wifi_ap_password;
  doc["target_temp"] = global_target_temp;

  LittleFS.begin();

  File config_file = LittleFS.open("/config.json", "w+"); // Datei zum schreiben öffnen;
  serializeJson(doc, config_file);
  config_file.close();
}
