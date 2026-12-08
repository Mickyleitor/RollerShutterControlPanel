#pragma once

// =============================================================================
// Configuracion persistente del panel.
//
// La configuracion se guarda como JSON en LittleFS (SETTINGS_FILE_PATH). En RAM
// se usa la global `settings`, como siempre. Los nombres EEPROM_* se mantienen
// para no tocar a quien los llama (lcd.h, buzzer.h, .ino), aunque ya no se
// escribe en la EEPROM.
//
// Reglas para anadir un ajuste nuevo:
//   1. Anadir el campo al struct correspondiente (en cualquier posicion).
//   2. Darle su valor por defecto en Settings_LoadDefaults().
//   3. Anadir una linea en Settings_ToJson() y otra en Settings_FromJson().
// Si una clave falta en el fichero, se queda con su valor por defecto; las
// claves desconocidas se ignoran. Asi nunca se pierde la configuracion guardada.
//
// No renombrar ni cambiar el tipo de una clave JSON existente. Si hiciera falta,
// leer tambien la clave antigua en Settings_FromJson() y subir
// SETTINGS_FORMAT_VERSION.
//
// Arranque (EEPROM_Begin):
//   1. JSON valido en LittleFS -> se usa.
//   2. Si no                   -> valores por defecto y se guardan.
//
// Historia: hasta 08f564f la configuracion era un struct binario con CRC16 en
// la EEPROM. La migracion a JSON se hizo en un firmware intermedio y despues se
// elimino. Ese bloque antiguo sigue en la flash sin tocar: el firmware 08f564f
// lo leeria si se volviera a el.
// =============================================================================

#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>

#include "basic_defines.h"

#define SETTINGS_FILE_PATH                                       "/settings.json"
#define SETTINGS_TMP_FILE_PATH                                    "/settings.tmp"
#define SETTINGS_FORMAT_VERSION                                              (1)

static unsigned long EEPROM_Scheduled_Write_At    = 0;
static unsigned long EEPROM_Scheduled_Write_Delay = 0;
static bool EEPROM_Scheduled_Write_Enabled        = false;
static bool Settings_FsMounted                    = false;

struct WifiSettings {
    char ssid_sta[64];
    char password_sta[64];
    bool wifi_enabled;
    bool ota_enabled;
};

struct OpenWeatherMapSettings {
    char appid[64];
    double lat;
    double lon;
};

struct BuzzerSettings {
    uint32_t general_volume; // Volume
    bool isEnabled;          // True if buzzer is enabled
};

struct AlexaSettings {
    bool enabled; // Control de las persianas con Alexa (AlexaManager.h)
};

struct Settings {
    struct WifiSettings wifiSettings;
    struct OpenWeatherMapSettings openWeatherMapSettings;
    struct BuzzerSettings buzzerSettings;
    struct AlexaSettings alexaSettings;
} settings;

static void Settings_LoadDefaults(Settings* s) {
    memset(s, 0, sizeof(Settings));
    strlcpy(s->wifiSettings.ssid_sta, DEFAULT_STA_SSID, sizeof(s->wifiSettings.ssid_sta));
    strlcpy(s->wifiSettings.password_sta,
            DEFAULT_STA_PASSWORD,
            sizeof(s->wifiSettings.password_sta));
    s->wifiSettings.wifi_enabled = DEFAULT_WIFI_ENABLED;
    s->wifiSettings.ota_enabled  = DEFAULT_WIFI_OTA_ENABLED;
    strlcpy(s->openWeatherMapSettings.appid,
            DEFAULT_OPENWEATHERMAP_APPID,
            sizeof(s->openWeatherMapSettings.appid));
    s->openWeatherMapSettings.lat    = DEFAULT_OPENWEATHERMAP_LOCATION_LAT;
    s->openWeatherMapSettings.lon    = DEFAULT_OPENWEATHERMAP_LOCATION_LON;
    s->buzzerSettings.general_volume = DEFAULT_BUZZER_VOLUME;
    s->buzzerSettings.isEnabled      = DEFAULT_BUZZER_ENABLED;
    s->alexaSettings.enabled         = DEFAULT_ALEXA_ENABLED;
}

static void Settings_ToJson(const Settings* s, JsonDocument& doc) {
    doc["version"] = SETTINGS_FORMAT_VERSION;

    JsonObject wifi  = doc["wifi"].to<JsonObject>();
    // Cast explicito: los char[N] se guardan como cadena C (hasta el '\0').
    wifi["ssid"]     = (const char*)s->wifiSettings.ssid_sta;
    wifi["password"] = (const char*)s->wifiSettings.password_sta;
    wifi["enabled"]  = s->wifiSettings.wifi_enabled;
    wifi["ota"]      = s->wifiSettings.ota_enabled;

    JsonObject owm = doc["openweathermap"].to<JsonObject>();
    owm["appid"]   = (const char*)s->openWeatherMapSettings.appid;
    owm["lat"]     = s->openWeatherMapSettings.lat;
    owm["lon"]     = s->openWeatherMapSettings.lon;

    JsonObject buzzer = doc["buzzer"].to<JsonObject>();
    buzzer["volume"]  = s->buzzerSettings.general_volume;
    buzzer["enabled"] = s->buzzerSettings.isEnabled;

    JsonObject alexa = doc["alexa"].to<JsonObject>();
    alexa["enabled"] = s->alexaSettings.enabled;
}

// Solo sobrescribe un campo si la clave existe y tiene el tipo esperado.
template <typename T>
static void Settings_ReadValue(T* dst, JsonVariantConst v) {
    if (v.is<T>()) {
        *dst = v.as<T>();
    }
}

static void Settings_ReadString(char* dst, size_t dstSize, JsonVariantConst v) {
    if (v.is<const char*>()) {
        strlcpy(dst, v.as<const char*>(), dstSize);
    }
}

static void Settings_FromJson(JsonDocument& doc, Settings* s) {
    JsonVariantConst wifi = doc["wifi"];
    Settings_ReadString(s->wifiSettings.ssid_sta, sizeof(s->wifiSettings.ssid_sta), wifi["ssid"]);
    Settings_ReadString(s->wifiSettings.password_sta,
                        sizeof(s->wifiSettings.password_sta),
                        wifi["password"]);
    Settings_ReadValue(&s->wifiSettings.wifi_enabled, wifi["enabled"]);
    Settings_ReadValue(&s->wifiSettings.ota_enabled, wifi["ota"]);

    JsonVariantConst owm = doc["openweathermap"];
    Settings_ReadString(s->openWeatherMapSettings.appid,
                        sizeof(s->openWeatherMapSettings.appid),
                        owm["appid"]);
    Settings_ReadValue(&s->openWeatherMapSettings.lat, owm["lat"]);
    Settings_ReadValue(&s->openWeatherMapSettings.lon, owm["lon"]);

    JsonVariantConst buzzer = doc["buzzer"];
    Settings_ReadValue(&s->buzzerSettings.general_volume, buzzer["volume"]);
    Settings_ReadValue(&s->buzzerSettings.isEnabled, buzzer["enabled"]);

    JsonVariantConst alexa = doc["alexa"];
    Settings_ReadValue(&s->alexaSettings.enabled, alexa["enabled"]);
}

// Devuelve true si habia un JSON valido y se ha aplicado sobre *s.
static bool Settings_LoadFromFs(Settings* s) {
    if (!Settings_FsMounted || !LittleFS.exists(SETTINGS_FILE_PATH)) {
        return false;
    }
    File f = LittleFS.open(SETTINGS_FILE_PATH, "r");
    if (!f) {
        Serial.println("Config: no se puede abrir " SETTINGS_FILE_PATH);
        return false;
    }
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err || !doc.is<JsonObject>()) {
        Serial.println("Config: JSON no valido (" + String(err.c_str()) + ")");
        return false;
    }
    int version = doc["version"] | 0;
    if (version > SETTINGS_FORMAT_VERSION) {
        Serial.println(
                "Config: fichero de una version mas nueva (" + String(version)
                + "), se leen las claves conocidas.");
    }
    Settings_FromJson(doc, s);
    return true;
}

// Escribe en un fichero temporal y lo renombra: un corte de luz deja el
// fichero anterior o el nuevo, nunca uno a medias.
//
// Las interrupciones GPIO (botones) se enmascaran mientras se escribe en la
// flash: la ISR de buttons.h llama a Ticker (codigo en flash), y si salta
// durante una escritura el ESP se cuelga (excepcion 0 en Ticker::detach).
// Una pulsacion durante ese tiempo no se pierde: queda pendiente y se atiende
// al desenmascarar. El firmware antiguo hacia lo mismo con noInterrupts().
static bool Settings_WriteFiles(JsonDocument& doc) {
    File f = LittleFS.open(SETTINGS_TMP_FILE_PATH, "w");
    if (!f) {
        Serial.println("Config: no se puede crear " SETTINGS_TMP_FILE_PATH);
        return false;
    }
    size_t expected = measureJson(doc);
    size_t written  = serializeJson(doc, f);
    f.close();
    if (written != expected) {
        Serial.println("Config: escritura incompleta, no se guarda.");
        LittleFS.remove(SETTINGS_TMP_FILE_PATH);
        return false;
    }
    if (!LittleFS.rename(SETTINGS_TMP_FILE_PATH, SETTINGS_FILE_PATH)) {
        Serial.println("Config: no se puede renombrar el fichero temporal.");
        return false;
    }
    return true;
}

static bool Settings_SaveToFs(const Settings* s) {
    if (!Settings_FsMounted) {
        Serial.println("Config: LittleFS no montado, no se guarda.");
        return false;
    }
    JsonDocument doc;
    Settings_ToJson(s, doc);

    ETS_GPIO_INTR_DISABLE();
    bool ok = Settings_WriteFiles(doc);
    ETS_GPIO_INTR_ENABLE();

    if (ok) {
        Serial.println("Config: guardada en " SETTINGS_FILE_PATH);
    }
    return ok;
}

void EEPROM_Schedule_Write(unsigned long delayMs) {
    EEPROM_Scheduled_Write_At      = millis();
    EEPROM_Scheduled_Write_Delay   = delayMs;
    EEPROM_Scheduled_Write_Enabled = true;
}

void EEPROM_Write(Settings* data) {
    if (data == nullptr) {
        return;
    }
    Settings_SaveToFs(data);
}

void EEPROM_Handler() {
    if (EEPROM_Scheduled_Write_Enabled) {
        if ((millis() - EEPROM_Scheduled_Write_At) >= EEPROM_Scheduled_Write_Delay) {
            EEPROM_Scheduled_Write_Enabled = false;
            EEPROM_Write(&settings);
        }
    }
}

void EEPROM_Begin(Settings* data) {
    if (data == nullptr) {
        return;
    }

    Settings_LoadDefaults(data);

    // La primera vez la particion no tiene formato: begin() la formatea sola.
    Settings_FsMounted = LittleFS.begin();
    if (!Settings_FsMounted) {
        Serial.println("Config: no se pudo montar LittleFS.");
    }

    if (Settings_LoadFromFs(data)) {
        Serial.println("Config: cargada de " SETTINGS_FILE_PATH);
        return;
    }

    // Sin JSON valido: data sigue con los valores por defecto.
    Serial.println("Config: no hay configuracion valida, valores por defecto.");
    Settings_SaveToFs(data);
}
