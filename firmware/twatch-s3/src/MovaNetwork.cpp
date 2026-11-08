#include "MovaRuntime.h"
#include "MovaProtocol.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <BLEDevice.h>
#include <BLESecurity.h>
#include <esp_gap_ble_api.h>
#include <time.h>
#include <atomic>
#if __has_include("MovaRootCA.h")
#include "MovaRootCA.h"
#else
#define MOVA_ROOT_CA_PEM ""
#endif

namespace {
Preferences store;
BLECharacteristic *statusCharacteristic;
BLEServer *bleServer;
String deviceId, deviceToken, apiUrl, setupCode, requestId, cachedState, message;
std::atomic<uint32_t> setupUntil{0}, setupPasskey{0};
std::atomic<bool> setupOpen{false};
uint32_t lastPoll = 0, lastReconnect = 0, lastSosAttempt = 0;
bool online = false, sosPending = false;
size_t networkCursor = 0;
DynamicJsonDocument networks(4096);

bool windowOpen() { return setupOpen && int32_t(setupUntil - millis()) > 0; }

void bleStatus(const char *phase, const String &error = "") {
  StaticJsonDocument<512> data;
  data["v"] = 1; data["code"] = setupCode; data["deviceId"] = deviceId;
  data["request"] = requestId; data["phase"] = phase;
  if (error.length()) data["error"] = error;
  String json; serializeJson(data, json);
  statusCharacteristic->setValue(json.c_str());
}

void publish() {
  DynamicJsonDocument data(32768);
  if (cachedState.length()) deserializeJson(data, cachedState);
  data["online"] = online; data["message"] = message;
  data["setupCode"] = windowOpen() ? setupCode : "";
  data["paired"] = deviceId.length() > 0;
  data["sosPending"] = sosPending;
  MovaUpdate update{new String()}; serializeJson(data, *update.json);
  if (xQueueSend(movaUpdates, &update, 0) != pdTRUE) delete update.json;
}

bool privateIPv4(const IPAddress &ip) {
  return ip[0] == 10 || (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31) || (ip[0] == 192 && ip[1] == 168);
}

String resolvedUrl() {
  if (apiUrl.startsWith("https://")) return apiUrl;
#if MOVA_ALLOW_LOCAL_HTTP
  if (!apiUrl.startsWith("http://")) return "";
  String host = apiUrl.substring(7);
  int colon = host.indexOf(':');
  if (colon >= 0) host = host.substring(0, colon);
  if (host.indexOf('/') >= 0 || host.indexOf('@') >= 0) return "";
  IPAddress ip;
  if (host.endsWith(".local")) ip = MDNS.queryHost(host.substring(0, host.length()-6).c_str(), 1500);
  else if (!WiFi.hostByName(host.c_str(), ip)) return "";
  if (!privateIPv4(ip)) return ""; // Development HTTP never sends credentials to a public address.
  String url = apiUrl; url.replace(host, ip.toString()); return url;
#else
  return "";
#endif
}

int api(const char *method, const String &path, const String &body, String &result) {
  if (WiFi.status() != WL_CONNECTED) return -1;
  const String base = resolvedUrl();
  if (!base.length()) return -2;
  WiFiClient plain;
  WiFiClientSecure secure;
  HTTPClient http;
  http.setConnectTimeout(4000); http.setTimeout(5000);
  if (base.startsWith("https://")) {
    if (!strlen(MOVA_ROOT_CA_PEM)) return -3;
    // Reject HTTPS when time/CA are unavailable; never use setInsecure().
    if (time(nullptr) < 1700000000) return -4;
    secure.setCACert(MOVA_ROOT_CA_PEM);
    if (!http.begin(secure, base + path)) return -2;
  } else if (!http.begin(plain, base + path)) return -2;
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  http.addHeader("Authorization", "Bearer " + deviceToken);
  http.addHeader("Content-Type", "application/json");
  const int code = http.sendRequest(method, body);
  // The server owns task/query limits; cap input so a bad response cannot exhaust RAM.
  if (code > 0 && http.getSize() <= 24576) result = http.getString();
  http.end();
  return code;
}

String statePath() { return "/api/devices/" + deviceId + "/state"; }

bool acceptState(const String &response) {
  DynamicJsonDocument data(32768);
  if (deserializeJson(data,response) || !data["payload"].is<JsonObject>() || data["deviceId"] != deviceId) return false;
  cachedState = response;
  // Keep the emergency contact and last recorded mood available offline after reboot.
  String contact; serializeJson(data["emergencyContact"],contact);
  if (store.getString("contact") != contact) store.putString("contact",contact);
  String mood; serializeJson(data["payload"]["mood"],mood);
  if (store.getString("lastMood","null") != mood) store.putString("lastMood",mood);
  online = true; message = "Conectado por Wi-Fi"; return true;
}

bool pollState() {
  if (!deviceId.length()) return false;
  String response;
  const int code = api("GET",statePath(),"",response);
  if (code == 200 && acceptState(response)) { publish(); return true; }
  online = false;
  message = code == 401 ? "Vinculación no válida. Revisa el teléfono." : "Sin conexión con la API";
  publish(); return false;
}

void rememberNetwork(const String &ssid, const String &password) {
  // MRU: keep exactly five verified networks, deduplicate by SSID, evict the oldest.
  DynamicJsonDocument next(4096); auto list=next.to<JsonArray>();
  auto first=list.createNestedObject(); first["ssid"]=ssid; first["password"]=password;
  for (JsonObject n:networks.as<JsonArray>()) {
    if (list.size() >= 5) break;
    if (n["ssid"].as<String>() == ssid) continue;
    list.add(n);
  }
  String value; serializeJson(next,value); store.putString("networks",value);
  networks.clear(); deserializeJson(networks,value); networkCursor=0;
}

bool connectWifi(const String &ssid, const String &password) {
  WiFi.disconnect(false,false);
  WiFi.begin(ssid.c_str(),password.c_str());
  const uint32_t start=millis();
  while (WiFi.status()!=WL_CONNECTED && millis()-start<15000) vTaskDelay(pdMS_TO_TICKS(100));
  if (WiFi.status()!=WL_CONNECTED) return false;
  configTime(0,0,"pool.ntp.org","time.google.com");
  return true;
}

class SecurityCallbacks : public BLESecurityCallbacks {
 uint32_t onPassKeyRequest() override { return setupPasskey.load(); }
 void onPassKeyNotify(uint32_t) override {}
 bool onConfirmPIN(uint32_t) override { return false; }
 bool onSecurityRequest() override { return windowOpen(); }
 void onAuthenticationComplete(esp_ble_auth_cmpl_t result) override {
   if (!result.success) esp_ble_gap_disconnect(result.bd_addr);
 }
};

class ServerCallbacks : public BLEServerCallbacks {
 void onDisconnect(BLEServer *) override {
   if (windowOpen()) BLEDevice::startAdvertising();
 }
};

class ProvisionCallbacks : public BLECharacteristicCallbacks {
 String frame;
 uint32_t started=0;
 void onWrite(BLECharacteristic *characteristic) override {
   if (!windowOpen()) { frame=""; return; }
   if (frame.length() && millis()-started>10000) frame="";
   if (!frame.length()) started=millis();
   const std::string part=characteristic->getValue();
   for (char c:part) {
     if (c=='\n') {
       MovaCommand command{};
       if (frame.length()<sizeof(command.json)) {
         frame.toCharArray(command.json,sizeof(command.json));
         xQueueSend(movaCommands,&command,0);
       }
       frame="";
     } else if (frame.length()<2047) frame+=c;
     else { frame=""; return; }
   }
 }
};

void openSetup() {
  setupCode=String(100000 + esp_random()%900000);
  setupUntil=millis()+600000; setupOpen=true;
  const uint32_t passkey=setupCode.toInt();
  setupPasskey=passkey;
  esp_ble_gap_set_security_param(ESP_BLE_SM_SET_STATIC_PASSKEY,(void*)&passkey,sizeof(passkey));
  BLEDevice::getAdvertising()->stop();
  BLEAdvertisementData scanData; scanData.setName(("MOVA-"+setupCode).c_str());
  BLEDevice::getAdvertising()->setScanResponseData(scanData);
  BLEDevice::startAdvertising();
  requestId=""; bleStatus("waiting");
  message="Configura el Wi-Fi desde el teléfono"; publish();
}

void provision(JsonDocument &data) {
  if (!windowOpen() || data["v"]!=1 || data["code"].as<String>()!=setupCode) return;
  requestId=data["request"].as<String>().substring(0,20);
  const String ssid=data["ssid"]|"", password=data["password"]|"", proposedUrl=data["apiUrl"]|"";
  bool hex64=password.length()==64;
  for (char c:password) if (!isxdigit(c)) hex64=false;
  if (!ssid.length() || ssid.length()>32 || !((password.length()>=8 && password.length()<=63)||hex64) ||
      proposedUrl.length()>200 || !(proposedUrl.startsWith("http://")||proposedUrl.startsWith("https://")) ||
      proposedUrl.indexOf('@')>=0 || proposedUrl.indexOf('?')>=0 || proposedUrl.indexOf('#')>=0) {
    bleStatus("error","Datos Wi-Fi o dirección API inválidos"); return;
  }
  const String newId=data["deviceId"]|"", newToken=data["token"]|"";
  if (!deviceId.length()) {
    if (!newId.startsWith("MOVA-") || newId.length()>80 || !newToken.startsWith("dev_") || newToken.length()!=68) {
      bleStatus("error","Falta completar la vinculación en el teléfono"); return;
    }
    // Save bootstrap identity before Wi-Fi so a power loss or bad password can be retried.
    deviceId=newId; deviceToken=newToken;
    store.putString("deviceId",deviceId); store.putString("token",deviceToken);
  } else if (newId.length() && (newId!=deviceId || newToken!=deviceToken)) {
    bleStatus("error","El reloj ya pertenece a otra vinculación"); return;
  }
  bleStatus("connecting");
  message="Comprobando Wi-Fi…"; publish();
  if (!connectWifi(ssid,password)) {
    bleStatus("error","No conecta al Wi-Fi. Revisa clave y red de 2,4 GHz.");
    online=false; message="No se pudo conectar a la red"; publish(); return;
  }
  rememberNetwork(ssid,password);
  apiUrl=proposedUrl; while(apiUrl.endsWith("/"))apiUrl.remove(apiUrl.length()-1);
  store.putString("api",apiUrl);
  if (apiUrl.startsWith("https://")) {
    uint32_t start=millis();
    while(time(nullptr)<1700000000 && millis()-start<5000)vTaskDelay(pdMS_TO_TICKS(100));
  }
  if (!pollState()) { bleStatus("error","Wi-Fi conectado, pero la API no responde. Revisa dirección/CA."); return; }
  bleStatus("ready");
  // Leave the authenticated connection alive briefly for the phone's final read.
  setupUntil=millis()+10000;
}

void command(JsonDocument &data) {
  const String action=data["action"]|"";
  if (action=="setup") { openSetup(); return; }
  if (data.containsKey("ssid")) { provision(data); return; }
  if (action=="sos") { sosPending=true; store.putBool("sos",true); message="SOS pendiente de conexión"; publish(); return; }
  String path,body,response;
  StaticJsonDocument<256> payload;
  if (action=="mood") { path=statePath(); payload["mood"]=data["mood"]; }
  else if (action=="telemetry") { path=statePath(); payload["battery"]=data["battery"]; }
  else if (action=="task") { path=statePath(); payload["activities"][data["id"].as<String>()]=data["done"]; }
  else if (action=="answer") { path="/api/devices/"+deviceId+"/queries/"+data["id"].as<String>()+"/answer";payload["answer"]=data["answer"]; }
  else if (action=="delivered") { path="/api/devices/"+deviceId+"/queries/"+data["id"].as<String>()+"/delivered"; }
  else if (action=="prompt" || action=="followup") {
    path="/api/devices/"+deviceId+"/emotions/"+data["id"].as<String>()+(action=="prompt"?"/prompt":"/answer");
    if(action=="followup")payload["stillFeeling"]=data["answer"];
  } else return;
  serializeJson(payload,body);
  const int code=api(path==statePath()?"PATCH":"POST",path,body,response);
  if (code==200) {
    if(path==statePath()) {
      DynamicJsonDocument saved(32768); deserializeJson(saved,response);
      String value; serializeJson(saved["state"],value); acceptState(value);
    } else acceptState(response);
  } else {
    online=false; message="No se guardó. Reintenta al conectar.";
    if(code==409) { pollState(); message="La consulta ya no está disponible"; }
  }
  publish();
}
}

void movaNetworkTask(void *) {
  store.begin("mova",false);
  deviceId=store.getString("deviceId"); deviceToken=store.getString("token"); apiUrl=store.getString("api");
  sosPending=store.getBool("sos",false);
  if(deserializeJson(networks,store.getString("networks","[]")) || !networks.is<JsonArray>())networks.to<JsonArray>();
  cachedState="{\"emergencyContact\":"+store.getString("contact","null")+
      ",\"payload\":{\"mood\":"+store.getString("lastMood","null")+"}}";
  WiFi.mode(WIFI_STA); WiFi.persistent(false); WiFi.setAutoReconnect(true);
  MDNS.begin(("mova-"+String(uint32_t(ESP.getEfuseMac()),HEX)).c_str());
  BLEDevice::init("MOVA");
  BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT_MITM);
  BLEDevice::setSecurityCallbacks(new SecurityCallbacks());
  auto security=new BLESecurity();
  security->setAuthenticationMode(ESP_LE_AUTH_REQ_SC_MITM_BOND);
  security->setCapability(ESP_IO_CAP_OUT);
  security->setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK|ESP_BLE_ID_KEY_MASK);
  security->setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK|ESP_BLE_ID_KEY_MASK);
  bleServer=BLEDevice::createServer();bleServer->setCallbacks(new ServerCallbacks());
  auto service=bleServer->createService(MOVA_SETUP_SERVICE);
  auto input=service->createCharacteristic(MOVA_SETUP_WRITE,BLECharacteristic::PROPERTY_WRITE);
  input->setAccessPermissions(ESP_GATT_PERM_WRITE_ENC_MITM);input->setCallbacks(new ProvisionCallbacks());
  statusCharacteristic=service->createCharacteristic(MOVA_SETUP_STATUS,BLECharacteristic::PROPERTY_READ);
  statusCharacteristic->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM);
  service->start();
  BLEDevice::getAdvertising()->addServiceUUID(MOVA_SETUP_SERVICE);
  if(!deviceId.length())openSetup();else{message="Conectando…";publish();}
  while(true) {
    MovaCommand next;
    if(xQueueReceive(movaCommands,&next,pdMS_TO_TICKS(40))==pdTRUE) {
      StaticJsonDocument<3072> data;
      if(!deserializeJson(data,next.json))command(data);
      memset(&next,0,sizeof(next));
    }
    if(setupOpen&&!windowOpen()) {
      setupOpen=false;BLEDevice::getAdvertising()->stop();
      if(bleServer->getConnectedCount())bleServer->disconnect(bleServer->getConnId());
      publish();
    }
    if(WiFi.status()!=WL_CONNECTED) {
      const bool wasOnline=online;
      online=false;
      if(wasOnline) {message="Sin Wi-Fi · reconectando";publish();}
      if(networks.size() && millis()-lastReconnect>16000) {
        lastReconnect=millis();
        JsonObject n=networks[networkCursor++%networks.size()];
        connectWifi(n["ssid"].as<String>(),n["password"].as<String>());
      }
    }
    if(deviceId.length() && WiFi.status()==WL_CONNECTED) {
      if(sosPending && millis()-lastSosAttempt>6000) {
        lastSosAttempt=millis();String response;
        if(api("PATCH",statePath(),"{\"sos\":true}",response)==200) {
          sosPending=false;store.putBool("sos",false);pollState();
        }
      }
      if(millis()-lastPoll>5000) { lastPoll=millis();pollState(); }
    }
  }
}
