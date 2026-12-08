#pragma once

// =============================================================================
// Control de las persianas con Alexa, en local (sin nube ni cuentas).
//
// Espalexa emula un puente Philips Hue. Para Alexa cada persiana es una luz
// regulable:
//   encender        -> subir
//   apagar          -> bajar
//   cambiar brillo  -> parar
// Para frases naturales ("sube la persiana izquierda") se crean Rutinas en la
// app de Alexa. Solo funciona con dispositivos Echo de la misma red.
//
// Se puede activar o desactivar desde el menu (CONFIG DE WIFI -> ALEXA).
// En los menus de configuracion no se atiende, igual que el OTA.
//
// El servidor web (puerto 80) es nuestro y se lo pasamos a Espalexa, para
// publicar tambien http://<ip>/debug con datos de diagnostico (motivo del
// ultimo reinicio, memoria, version...). La unidad no tiene acceso por serie.
// =============================================================================

#include <ESP8266WebServer.h>

#define ESPALEXA_MAXDEVICES                                                  (3)
#include <Espalexa.h>

#include "EEPROM_Utils.h"
#include "ESP8266_Utils.h"
#include "ShutterManager.h"
#include "basic_defines.h"
#include "persistentVars.h"
#include "rtcTime.h"

static Espalexa espalexa;
static ESP8266WebServer alexaWebServer(80);

static void alexa_serveDebugPage() {
    String page;
    page.reserve(768);
    page += "Version: " FW_VERSION " (" FW_BUILD_DATE ")\n";
    page += "Uptime (s): " + String(millis() / 1000) + "\n";
    page += "NTP sync: " + String(rtc_on_sync() ? "SI" : "NO");
    page += "  UTC: " + String((unsigned long)time(nullptr)) + "\n";
    page += "Reset reason: " + ESP.getResetReason() + "\n";
    page += "Reset info: " + ESP.getResetInfo() + "\n";
    page += "Soft reset count: " + String(persistentVars_get_softResetCount()) + "\n";
    page += "Free heap: " + String(ESP.getFreeHeap()) + "\n";
    page += "Max free block: " + String(ESP.getMaxFreeBlockSize()) + "\n";
    page += "Heap fragmentation (%): " + String(ESP.getHeapFragmentation()) + "\n";
    page += "Free cont stack (min): " + String(ESP.getFreeContStack()) + "\n";
    page += "IP: " + WiFi.localIP().toString() + "  RSSI: " + String(WiFi.RSSI()) + "\n";
    page += "WiFi: " + String(settings.wifiSettings.wifi_enabled ? "SI" : "NO");
    page += "  OTA: " + String(settings.wifiSettings.ota_enabled ? "SI" : "NO");
    page += "  Alexa: " + String(settings.alexaSettings.enabled ? "SI" : "NO") + "\n";
    page += "Volume: " + String(settings.buzzerSettings.general_volume) + "\n";
    alexaWebServer.send(200, "text/plain", page);
}

static void alexa_onShutterCommand(uint8_t shutterIndex, EspalexaDevice* device) {
    if (device == nullptr) {
        return;
    }
    switch (device->getLastChangedProperty()) {
        case EspalexaDeviceProperty::on:
            Serial.println("Alexa: subir persiana " + String(shutterIndex));
            shutterSubirPersiana(shutterIndex);
            break;
        case EspalexaDeviceProperty::off:
            Serial.println("Alexa: bajar persiana " + String(shutterIndex));
            shutterBajarPersiana(shutterIndex);
            break;
        case EspalexaDeviceProperty::bri:
            Serial.println("Alexa: parar persiana " + String(shutterIndex));
            shutterPararPersiana(shutterIndex);
            break;
        default:
            Serial.println("Alexa: orden ignorada para persiana " + String(shutterIndex));
            break;
    }
}

void alexa_handler(bool inConfigMode) {
    if (inConfigMode || !settings.wifiSettings.wifi_enabled || !settings.alexaSettings.enabled
        || !ESP8266Utils_isWifiConnected()) {
        return;
    }

    // Se inicializa una sola vez, con la primera conexion WiFi (como el OTA).
    static bool alexaInitialized = false;
    static bool alexaStarted     = false;
    if (!alexaInitialized) {
        alexaInitialized = true;

        // Sin ahorro de energia en la WiFi, para que el descubrimiento (SSDP)
        // sea fiable. El panel va conectado a la red electrica.
        WiFi.setSleepMode(WIFI_NONE_SLEEP);

        espalexa.addDevice(
                ALEXA_DEVICE_NAME_LEFT,
                [](EspalexaDevice* d) { alexa_onShutterCommand(0, d); },
                EspalexaDeviceType::dimmable);
        espalexa.addDevice(
                ALEXA_DEVICE_NAME_CENTER,
                [](EspalexaDevice* d) { alexa_onShutterCommand(1, d); },
                EspalexaDeviceType::dimmable);
        espalexa.addDevice(
                ALEXA_DEVICE_NAME_RIGHT,
                [](EspalexaDevice* d) { alexa_onShutterCommand(2, d); },
                EspalexaDeviceType::dimmable);

        // Con servidor propio, Espalexa no atiende la API de Hue por si solo:
        // todo lo que no sea /debug se le pasa a Espalexa.
        alexaWebServer.on("/debug", HTTP_GET, alexa_serveDebugPage);
        alexaWebServer.onNotFound([]() {
            if (!espalexa.handleAlexaApiCall(alexaWebServer.uri(), alexaWebServer.arg(0))) {
                alexaWebServer.send(404, "text/plain", "Not found");
            }
        });

        alexaStarted = espalexa.begin(&alexaWebServer);
        if (alexaStarted) {
            Serial.println("Alexa: iniciado en " + WiFi.localIP().toString());
        } else {
            Serial.println("Alexa: no se pudo iniciar (multicast).");
        }
    }

    if (alexaStarted) {
        espalexa.loop();
    }
}
