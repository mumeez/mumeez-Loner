#ifdef ARDUINO

#include "hal/esp32/esp32_net.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <WebServer.h>
#include <WiFi.h>
#include <time.h>

#include "hal/esp32/ble_hid_keymap.h"
#include "hal/esp32/manifest_builder.h"

namespace eink::esp32 {

namespace {
WebServer* gServer = nullptr;
std::string gUploadPath;
std::string gUploadBuf;
Esp32Net* gNetInstance = nullptr;
uint8_t gPrevKeys[6] = {0};

static const char* kIndexHtml =
    "<!doctype html><html><head><meta charset=utf-8><title>Mumeez E-Ink Drop</title>"
    "<style>body{font-family:Georgia,serif;max-width:640px;margin:2rem auto;background:#f4f2ec;color:#1a1a1a}"
    "button,input,select{font:inherit;padding:.4rem .7rem;border:1px solid #1a1a1a;background:#fff}</style></head>"
    "<body><h1>Mumeez E-Ink · Wi-Fi Drop</h1>"
    "<form method=POST action=/upload enctype=multipart/form-data>"
    "<select name=dir><option value=/books>/books</option><option value=/notes>/notes</option>"
    "<option value=/cheatsheets>/cheatsheets</option></select> "
    "<input type=file name=file required> <button type=submit>Upload</button></form>"
    "<p><a href=/api/manifest>View JSON Manifest (/api/manifest)</a></p></body></html>";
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
    } else {
        WiFi.mode(WIFI_AP);
        WiFi.softAP("mumeez-ereader");
        outUrl = "http://" + std::string(WiFi.softAPIP().toString().c_str());
    }

    gServer = new WebServer(80);
    gServer->on("/", HTTP_GET, []() {
        gServer->send(200, "text/html", kIndexHtml);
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
        []() { gServer->send(200, "text/plain", "Uploaded! Press Back to upload another file."); },
        [this]() {
            HTTPUpload& up = gServer->upload();
            if (up.status == UPLOAD_FILE_START) {
                std::string dir = gServer->hasArg("dir") ? gServer->arg("dir").c_str() : "/books";
                gUploadPath = dir + "/" + std::string(up.filename.c_str());
                gUploadBuf.clear();
            } else if (up.status == UPLOAD_FILE_WRITE) {
                gUploadBuf.append(reinterpret_cast<const char*>(up.buf), up.currentSize);
            } else if (up.status == UPLOAD_FILE_END && storage_) {
                storage_->writeFile(gUploadPath, gUploadBuf);
                gUploadBuf.clear();
            }
        });
    gServer->begin();
    wifiActive_ = true;
    return true;
}

void Esp32Net::stopWifiDrop() {
    if (gServer) {
        gServer->stop();
        delete gServer;
        gServer = nullptr;
    }
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    wifiActive_ = false;
}

void Esp32Net::startBleScan() {
    gNetInstance = this;
    NimBLEDevice::init("Mumeez-EInk");
    NimBLEDevice::setSecurityAuth(true, false, true);
    NimBLEScan* scan = NimBLEDevice::getScan();
    scan->setActiveScan(true);
    NimBLEScanResults results = scan->start(4, false);
    for (int i = 0; i < results.getCount(); ++i) {
        NimBLEAdvertisedDevice dev = results.getDevice(i);
        if (dev.isAdvertisingService(NimBLEUUID(static_cast<uint16_t>(0x1812)))) {
            NimBLEClient* client = NimBLEDevice::createClient();
            if (client && client->connect(&dev)) {
                NimBLERemoteService* hid = client->getService(NimBLEUUID(static_cast<uint16_t>(0x1812)));
                if (hid) {
                    auto* chars = hid->getCharacteristics(true);
                    for (auto* c : *chars) {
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
                    bleName_ = dev.getName().empty() ? "BLE Keyboard" : dev.getName();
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
    if (wifiActive_ && gServer) {
        gServer->handleClient();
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
