#ifdef ARDUINO

#include "hal/esp32/esp32_net.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <NimBLEDevice.h>
#include <SD.h>
#include <WebServer.h>
#include <WiFi.h>
#include <time.h>

#include "hal/esp32/ble_hid_keymap.h"
#include "hal/esp32/manifest_builder.h"

namespace eink::esp32 {

namespace {
WebServer* gServer = nullptr;
DNSServer* gDns = nullptr;
std::string gUploadPath;
File gUploadFile;
bool gUploadOk = false;
Esp32Net* gNetInstance = nullptr;
uint8_t gPrevKeys[6] = {0};

static const char* kIndexHtml =
    "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>Loner · Wi-Fi Drop</title>"
    "<style>body{font-family:Georgia,serif;max-width:640px;margin:2rem auto;padding:0 1rem;background:#f4f2ec;color:#1a1a1a}"
    "button,input,select{font:inherit;padding:.45rem .7rem;border:1px solid #1a1a1a;background:#fff;margin:.25rem 0}"
    "hr{border:0;border-top:1px solid #1a1a1a;margin:1.5rem 0}</style></head>"
    "<body><h1>Loner · Wi-Fi Drop</h1>"
    "<form method=POST action=/upload enctype=multipart/form-data>"
    "<select name=dir><option value=/books>/books</option><option value=/notes>/notes</option>"
    "<option value=/cheatsheets>/cheatsheets</option></select> "
    "<input type=file name=file required> <button type=submit>Upload</button></form>"
    "<p><a href=/api/manifest>View JSON Manifest (/api/manifest)</a></p>"
    "<hr><h3>Optional: Save Home Wi-Fi</h3>"
    "<form method=POST action=/wifi>"
    "<input name=ssid placeholder='Wi-Fi Name (SSID)' required> "
    "<input name=pass type=password placeholder='Password'> "
    "<button type=submit>Save Wi-Fi</button></form>"
    "</body></html>";

std::string jsonEsc(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}
}  // namespace

bool Esp32Net::startWifiDrop(const std::string& ssid, const std::string& pass, std::string& outUrl) {
    stopWifiDrop();
    bool connected = false;
    if (!ssid.empty()) {
        WiFi.mode(WIFI_STA);
        WiFi.begin(ssid.c_str(), pass.c_str());
        uint32_t start = millis();
        while (WiFi.status() != WL_CONNECTED && (millis() - start) < 8000) {
            delay(100);
        }
        connected = (WiFi.status() == WL_CONNECTED);
    }

    if (connected) {
        outUrl = "http://" + std::string(WiFi.localIP().toString().c_str());
        configTime(0, 0, "pool.ntp.org", "time.nist.gov");
        if (clock_) clock_->markSynced();
        Serial.printf("[WiFiDrop] STA connected: %s\n", outUrl.c_str());
    } else {
        WiFi.mode(WIFI_AP);
        delay(100);
        IPAddress apIp(192, 168, 4, 1);
        WiFi.softAPConfig(apIp, apIp, IPAddress(255, 255, 255, 0));
        WiFi.softAP("loner-ereader");
        delay(200);
        outUrl = "http://" + std::string(WiFi.softAPIP().toString().c_str());
        gDns = new DNSServer();
        gDns->start(53, "*", WiFi.softAPIP());
        Serial.printf("[WiFiDrop] AP ready: SSID=loner-ereader URL=%s\n", outUrl.c_str());
    }

    gServer = new WebServer(80);
    gServer->on("/", HTTP_GET, []() {
        Serial.println("[WiFiDrop] GET /");
        gServer->send(200, "text/html", kIndexHtml);
    });
    gServer->on("/wifi", HTTP_POST, [this]() {
        std::string newSsid = gServer->hasArg("ssid") ? std::string(gServer->arg("ssid").c_str()) : "";
        std::string newPass = gServer->hasArg("pass") ? std::string(gServer->arg("pass").c_str()) : "";
        if (!storage_ || newSsid.empty()) {
            gServer->send(400, "text/plain", "Missing Wi-Fi SSID.");
            return;
        }
        std::string cfg;
        storage_->readFile("/state/config.json", cfg);
        std::string json = "{\"wifiSsid\":\"" + jsonEsc(newSsid) + "\",\"wifiPass\":\"" + jsonEsc(newPass) + "\"}\n";
        if (storage_->writeFile("/state/config.json", json)) {
            gServer->send(200, "text/plain", "Saved! Press Exit and reopen Wi-Fi Drop to join your home Wi-Fi.");
        } else {
            gServer->send(500, "text/plain", "Failed to save /state/config.json to SD card.");
        }
    });
    gServer->onNotFound([]() {
        gServer->sendHeader("Location", "http://192.168.4.1/", true);
        gServer->send(302, "text/plain", "");
    });
    gServer->on("/api/manifest", HTTP_GET, [this]() {
        if (!storage_) {
            gServer->send(500, "application/json", "{\"error\":\"no storage\"}");
            return;
        }
        gServer->send(200, "application/json", buildManifestJson(*storage_).c_str());
    });
    gServer->on(
        "/upload", HTTP_POST,
        []() {
            if (gUploadOk) {
                gServer->send(200, "text/plain", "Uploaded! Press Back to upload another file.");
            } else {
                gServer->send(500, "text/plain", "Upload failed: check SD card seating and FAT32 format.");
            }
        },
        [this]() {
            HTTPUpload& up = gServer->upload();
            if (up.status == UPLOAD_FILE_START) {
                if (gUploadFile) gUploadFile.close();
                gUploadOk = false;
                std::string dir = gServer->hasArg("dir") ? std::string(gServer->arg("dir").c_str()) : "/books";
                if (dir != "/books" && dir != "/notes" && dir != "/cheatsheets") dir = "/books";
                std::string name(up.filename.c_str());
                size_t slash = name.find_last_of("/\\");
                if (slash != std::string::npos) name = name.substr(slash + 1);
                if (name.empty() || name == "." || name == "..") return;
                if (storage_) storage_->mkdirs(dir);
                gUploadPath = dir + "/" + name;
                gUploadFile = SD.open(gUploadPath.c_str(), FILE_WRITE);
                gUploadOk = static_cast<bool>(gUploadFile);
            } else if (up.status == UPLOAD_FILE_WRITE) {
                if (gUploadOk && gUploadFile) {
                    size_t written = gUploadFile.write(up.buf, up.currentSize);
                    if (written != up.currentSize || gUploadFile.getWriteError()) {
                        gUploadOk = false;
                    }
                }
            } else if (up.status == UPLOAD_FILE_END) {
                if (gUploadFile) {
                    gUploadFile.flush();
                    if (gUploadFile.getWriteError()) gUploadOk = false;
                    gUploadFile.close();
                }
            } else if (up.status == UPLOAD_FILE_ABORTED) {
                gUploadOk = false;
                if (gUploadFile) gUploadFile.close();
                if (!gUploadPath.empty()) SD.remove(gUploadPath.c_str());
            }
        });
    gServer->begin();
    wifiActive_ = true;
    return true;
}

void Esp32Net::stopWifiDrop() {
    if (gDns) {
        gDns->stop();
        delete gDns;
        gDns = nullptr;
    }
    if (gServer) {
        gServer->stop();
        delete gServer;
        gServer = nullptr;
    }
    WiFi.softAPdisconnect(true);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    wifiActive_ = false;
}

void Esp32Net::startBleScan() {
    gNetInstance = this;
    NimBLEDevice::init("Loner-EInk");
    NimBLEDevice::setSecurityAuth(true, false, true);
    NimBLEScan* scan = NimBLEDevice::getScan();
    scan->setActiveScan(true);
    NimBLEScanResults results = scan->getResults(4000, false);
    for (int i = 0; i < results.getCount(); ++i) {
        const auto* dev = results.getDevice(i);
        if (dev && dev->isAdvertisingService(NimBLEUUID(static_cast<uint16_t>(0x1812)))) {
            NimBLEClient* client = NimBLEDevice::createClient();
            if (client && client->connect(dev)) {
                NimBLERemoteService* hid = client->getService(NimBLEUUID(static_cast<uint16_t>(0x1812)));
                if (hid) {
                    for (auto* c : hid->getCharacteristics(true)) {
                        if (c->getUUID().equals(NimBLEUUID(static_cast<uint16_t>(0x2A4D))) && c->canNotify()) {
                            c->subscribe(true, [](NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
                                if (!gNetInstance || len < 8) return;
                                uint8_t mods = data[0];
                                for (int k = 2; k < 8; ++k) {
                                    uint8_t u = data[k];
                                    if (u == 0) continue;
                                    bool wasDown = false;
                                    for (int p = 0; p < 6; ++p) if (gPrevKeys[p] == u) wasDown = true;
                                    if (!wasDown) {
                                        auto ev = hidUsageToEvent(u, mods);
                                        if (ev.type != hal::EventType::None) gNetInstance->keyQueue_.push(ev);
                                    }
                                }
                                memcpy(gPrevKeys, data + 2, 6);
                            });
                        }
                    }
                    bleConnected_ = true;
                    bleName_ = dev->getName().empty() ? "BLE Keyboard" : dev->getName();
                    return;
                }
            }
        }
    }
}

void Esp32Net::stopBle() {
    NimBLEDevice::deinit(true);
    bleConnected_ = false;
    bleName_.clear();
}

void Esp32Net::poll() {
    if (wifiActive_) {
        if (gDns) gDns->processNextRequest();
        if (gServer) gServer->handleClient();
    }
}

bool Esp32Net::popKeyEvent(hal::InputEvent& out) {
    if (keyQueue_.empty()) return false;
    out = std::move(keyQueue_.front());
    keyQueue_.pop();
    return true;
}

}  // namespace eink::esp32

#endif  // ARDUINO
