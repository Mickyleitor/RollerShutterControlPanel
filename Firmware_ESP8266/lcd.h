#pragma once

#include <LiquidCrystal_PCF8574.h>
#include <Wire.h>

#include "ESP8266_Utils.h"
#include "ShutterManager.h"
#include "basic_defines.h"
#include "buttons.h"
#include "persistentVars.h"
#include "rtcTime.h"

LiquidCrystal_PCF8574 _lcd(LCD_I2C_ADDRESS);
static bool buttonIsReleased             = false;
static unsigned long buttonHoldingTimeMs = 0;

struct WifiConfig {
    String ssid;
    String password;
    bool enabled;
    bool ota_enabled;
    bool alexa_enabled;
};

struct VolumeConfig {
    uint32_t previousVolume;
    bool previousBuzzerEnabled;
};

struct TimezoneConfig {
    time_t time;
    unsigned long whichIncrementIndex;
    long timezoneShift;
};

struct PendingConfig {
    struct WifiConfig wifi;
    struct VolumeConfig volume;
    struct TimezoneConfig timezone;
};

static PendingConfig pendingConfig;

#define LCD_SPECIAL_CHAR_BASE                                         (char)(10)
#define LCD_SPECIAL_CHAR_LEFT_ARROW            (char)(LCD_SPECIAL_CHAR_BASE + 0)
#define LCD_SPECIAL_CHAR_UP_ARROW              (char)(LCD_SPECIAL_CHAR_BASE + 1)
#define LCD_SPECIAL_CHAR_DOWN_ARROW            (char)(LCD_SPECIAL_CHAR_BASE + 2)
#define LCD_SPECIAL_CHAR_RIGHT_ARROW           (char)(LCD_SPECIAL_CHAR_BASE + 3)
#define LCD_SPECIAL_CHAR_STOP_ARROW            (char)(LCD_SPECIAL_CHAR_BASE + 4)
#define LCD_SPECIAL_CHAR_CONNECTED_SYMBOL      (char)(LCD_SPECIAL_CHAR_BASE + 5)
#define LCD_SPECIAL_CHAR_WARNING_SYMBOL        (char)(LCD_SPECIAL_CHAR_BASE + 6)
// Keep this in sync with the number of custom characters defined above.
// Maximum is 8, but we use only 7.
#define LCD_SPECIAL_CHAR_TOTAL_CHARS                                         (7)

#define LCD_SLIDE_OR_FLASH_SPEED_MS                                        (500)
#define LCD_HOLDING_TIME_CONFIRM_MS                                       (2000)

#define LCD_CLOCK_UPDATE_INTERVAL_MS                                     (60000)

void pantalla_apagarBrillo(void) { _lcd.setBacklight(0); }

void pantalla_encenderBrillo(void) { _lcd.setBacklight(255); }

void _sendLcdBuffer(String line1, String line2) {
    _lcd.home();
    _lcd.clear();
    for (int i = 0; i < 16; i++) {
        _lcd.setCursor(i, 0);
        if ((line1[i] >= LCD_SPECIAL_CHAR_BASE)
            && (line1[i] < LCD_SPECIAL_CHAR_BASE + LCD_SPECIAL_CHAR_TOTAL_CHARS)) {
            _lcd.write(line1[i] - LCD_SPECIAL_CHAR_BASE);
        } else {
            _lcd.print(line1[i]);
        }
        _lcd.setCursor(i, 1);
        if ((line2[i] >= LCD_SPECIAL_CHAR_BASE)
            && (line2[i] < LCD_SPECIAL_CHAR_BASE + LCD_SPECIAL_CHAR_TOTAL_CHARS)) {
            _lcd.write(line2[i] - LCD_SPECIAL_CHAR_BASE);
        } else {
            _lcd.print(line2[i]);
        }
    }
}

String _getScrollingText(String text, unsigned int visibleChars) {
    static unsigned long lastScrollTime = 0;
    static unsigned int scrollOffset    = 0;

    // Añadir separación al final para el efecto loop
    String scrollingSSID = text + String("   "); // espacio entre loops

    // Actualizar desplazamiento cada 200ms
    if (millis() - lastScrollTime >= LCD_SLIDE_OR_FLASH_SPEED_MS) {
        lastScrollTime = millis();
        scrollOffset++;
        if (scrollOffset >= scrollingSSID.length()) {
            scrollOffset = 0;
        }
    }

    // Construir ventana deslizante
    String scrolled;
    for (unsigned int i = 0; i < visibleChars; ++i) {
        int charIndex  = (scrollOffset + i) % scrollingSSID.length();
        scrolled      += scrollingSSID.charAt(charIndex);
    }

    while (scrolled.length() < visibleChars) {
        scrolled += " ";
    }

    return scrolled;
}

bool pantalla_sendLcdBuffer(String newBuffer) {
    static String bufferAnterior;
    if ((bufferAnterior != newBuffer) && (newBuffer != "")) {
        bufferAnterior = newBuffer;
        String line1   = newBuffer.substring(0, 16);
        String line2   = newBuffer.substring(16, 32);
        _sendLcdBuffer(line1, line2);
        return true;
    }
    return false;
}

bool pantalla_iniciar(int32_t timeout_ms) {
    // Search LCD into I2C line:
    while (timeout_ms > 0) {
        Wire.begin(2, 14);
        Wire.beginTransmission(LCD_I2C_ADDRESS);
        if (Wire.endTransmission() != 0) {
            // wait 2 seconds for reconnection:
            delay(2000);
            timeout_ms -= 2000;
        } else {
            // LCD found, we can continue
            break;
        }
    }

    if (timeout_ms <= 0) {
        return false;
    }

    _lcd.begin(16, 2);
    uint8_t customArrayChar[LCD_SPECIAL_CHAR_TOTAL_CHARS][8] = {
        // LCD_SPECIAL_CHAR_LEFT_ARROW
        { 0x00, 0x07, 0x0E, 0x1C, 0x1C, 0x0E, 0x07, 0x00 },
        // LCD_SPECIAL_CHAR_UP_ARROW
        { 0x00, 0x04, 0x0E, 0x1F, 0x1B, 0x11, 0x00, 0x00 },
        // LCD_SPECIAL_CHAR_DOWN_ARROW
        { 0x00, 0x00, 0x11, 0x1B, 0x1F, 0x0E, 0x04, 0x00 },
        // LCD_SPECIAL_CHAR_RIGHT_ARROW
        { 0x00, 0x1C, 0x0E, 0x07, 0x07, 0x0E, 0x1C, 0x00 },
        // LCD_SPECIAL_CHAR_STOP_ARROW
        { 0x00, 0x0E, 0x1B, 0x11, 0x11, 0x1B, 0x0E, 0x00 },
        // LCD_SPECIAL_CHAR_CONNECTED_SYMBOL
        { 0x04, 0x0E, 0x1B, 0x1B, 0x0E, 0x04, 0x04, 0x00 },
        // LCD_SPECIAL_CHAR_WARNING_SYMBOL
        { 0x0E, 0x11, 0x15, 0x15, 0x11, 0x15, 0x11, 0x0E }
    };
    for (int i = 0; i < LCD_SPECIAL_CHAR_TOTAL_CHARS; i++) {
        _lcd.createChar(i, customArrayChar[i]);
    }
    return true;
}

void pantalla_handleButtonInMenu(
        uint8_t* currentMenu,
        uint8_t currentButtonPressed,
        uint8_t currentButtonHolding) {
    uint8_t newMenu = *currentMenu;
    switch (newMenu) {
        case SELECCION_MENU_RELOJ:
            break;
        case SELECCION_MENU_PERSIANA_IZQUIERDA:
            // fall through
        case SELECCION_MENU_PERSIANA_CENTRAL:
            // fall through
        case SELECCION_MENU_PERSIANA_DERECHA: {
            uint8_t _localShutterIndex     = (SELECCION_MENU_PERSIANA_TO_INDEX(newMenu));
            ShutterStatus_t _shutterStatus = shutterGetStatus(_localShutterIndex);
            switch (currentButtonPressed) {
                case BUTTON_STATUS_LEFT:
                    newMenu--;
                    // Sanitize menu transition to left
                    if (newMenu < SELECCION_MENU_PERSIANA_IZQUIERDA) {
                        newMenu = SELECCION_MENU_CONFIG;
                    }
                    break;
                case BUTTON_STATUS_RIGHT:
                    newMenu++;
                    // Sanitize menu transition to right
                    if (newMenu > SELECCION_MENU_PERSIANA_DERECHA) {
                        newMenu = SELECCION_MENU_CONFIG;
                    }
                    break;
                case BUTTON_STATUS_UP:
                    buzzer_sound_button(true);
                    if ((_shutterStatus == SHUTTER_STATUS_MOVING_UP)
                        || _shutterStatus == SHUTTER_STATUS_MOVING_DOWN) {
                        shutterPararPersiana(_localShutterIndex);
                    } else {
                        shutterSubirPersiana(_localShutterIndex);
                    }
                    break;
                case BUTTON_STATUS_DOWN:
                    buzzer_sound_button(true);
                    if ((_shutterStatus == SHUTTER_STATUS_MOVING_DOWN)
                        || _shutterStatus == SHUTTER_STATUS_MOVING_UP) {
                        shutterPararPersiana(_localShutterIndex);
                    } else {
                        shutterBajarPersiana(_localShutterIndex);
                    }
                    break;
            }
            break;
        }
        case SELECCION_MENU_CONFIG: {
            switch (currentButtonPressed) {
                case BUTTON_STATUS_LEFT:
                    newMenu = SELECCION_MENU_PERSIANA_DERECHA;
                    break;
                case BUTTON_STATUS_RIGHT:
                    newMenu = SELECCION_MENU_PERSIANA_IZQUIERDA;
                    break;
                case BUTTON_STATUS_DOWN:
                    newMenu = SELECCION_MENU_CONFIG_FECHA_HORA;
                    break;
                case BUTTON_STATUS_UP:
                    buzzer_sound_error();
                    break;
            }
            break;
        }
        case SELECCION_MENU_CONFIG_FECHA_HORA: {
            switch (currentButtonPressed) {
                case BUTTON_STATUS_UP:
                    newMenu = SELECCION_MENU_CONFIG;
                    break;
                case BUTTON_STATUS_RIGHT:
                    pendingConfig.timezone.time                = time(NULL);
                    pendingConfig.timezone.whichIncrementIndex = 0;
                    newMenu = SELECCION_MENU_CONFIG_FECHA_HORA_AJUSTE;
                    break;
                case BUTTON_STATUS_DOWN:
                    newMenu = SELECCION_MENU_CONFIG_VOLUMEN;
                    break;
                case BUTTON_STATUS_LEFT:
                    buzzer_sound_error();
                    break;
            }
            break;
        }
        case SELECCION_MENU_CONFIG_FECHA_HORA_AJUSTE: {
            static const unsigned long incs[5] = {
                3600UL,    // hours
                60UL,      // minutes
                86400UL,   // days
                2592000UL, // months (~30d)
                31536000UL // years (~365d)
            };
            static const unsigned long incsCount = sizeof(incs) / sizeof(incs[0]);

            switch (currentButtonPressed) {
                case BUTTON_STATUS_LEFT:
                    if (pendingConfig.timezone.whichIncrementIndex) {
                        pendingConfig.timezone.whichIncrementIndex--;
                    } else {
                        newMenu = SELECCION_MENU_CONFIG_FECHA_HORA;
                    }
                    break;
                case BUTTON_STATUS_RIGHT:
                    if (pendingConfig.timezone.whichIncrementIndex < (incsCount - 1)) {
                        pendingConfig.timezone.whichIncrementIndex++;
                    } else {
                        pendingConfig.timezone.timezoneShift
                                = persistentVars_get_rtcTime().timezoneShift;
                        newMenu = SELECCION_MENU_CONFIG_ZONA_HORARIA_AJUSTE;
                    }
                    break;
                case BUTTON_STATUS_UP:
                    pendingConfig.timezone.time += incs[pendingConfig.timezone.whichIncrementIndex];
                    break;
                case BUTTON_STATUS_DOWN:
                    pendingConfig.timezone.time -= incs[pendingConfig.timezone.whichIncrementIndex];
                    break;
            }

            if (pendingConfig.timezone.time < 0) {
                pendingConfig.timezone.time = 0;
            }

            break;
        }
        case SELECCION_MENU_CONFIG_ZONA_HORARIA_AJUSTE: {
            switch (currentButtonPressed) {
                case BUTTON_STATUS_LEFT:
                    pendingConfig.timezone.whichIncrementIndex = 0;
                    newMenu = SELECCION_MENU_CONFIG_FECHA_HORA_AJUSTE;
                    break;
                case BUTTON_STATUS_RIGHT:
                    buzzer_sound_accept();
                    rtc_set(pendingConfig.timezone.time, pendingConfig.timezone.timezoneShift);
                    newMenu = SELECCION_MENU_CONFIG;
                    break;
                case BUTTON_STATUS_UP:
                    pendingConfig.timezone.timezoneShift += 3600;       // Increase by 1 hour
                    if (pendingConfig.timezone.timezoneShift > 43200) { // 12 hours in seconds
                        pendingConfig.timezone.timezoneShift = 43200;
                    }
                    break;
                case BUTTON_STATUS_DOWN:
                    pendingConfig.timezone.timezoneShift -= 3600;        // Decrease by 1 hour
                    if (pendingConfig.timezone.timezoneShift < -43200) { // -12 hours in seconds
                        pendingConfig.timezone.timezoneShift = -43200;
                    }
                    break;
            }
            break;
        }
        case SELECCION_MENU_CONFIG_VOLUMEN: {
            buttonIsReleased = true;
            switch (currentButtonPressed) {
                case BUTTON_STATUS_UP:
                    newMenu = SELECCION_MENU_CONFIG_FECHA_HORA;
                    break;
                case BUTTON_STATUS_RIGHT:
                    pendingConfig.volume.previousVolume        = buzzer_get_volume();
                    pendingConfig.volume.previousBuzzerEnabled = buzzer_is_enabled();
                    buttonIsReleased                           = false;
                    newMenu = SELECCION_MENU_CONFIG_VOLUMEN_AJUSTE;
                    break;
                case BUTTON_STATUS_DOWN:
                    newMenu = SELECCION_MENU_CONFIG_DEBUG;
                    break;
                case BUTTON_STATUS_LEFT:
                    buzzer_sound_error();
                    break;
            }
            break;
        }
        case SELECCION_MENU_CONFIG_VOLUMEN_AJUSTE:
            if (!buttonIsReleased) {
                if (currentButtonHolding != BUTTON_STATUS_NONE) {
                    break; // We are waiting for the button to be released
                }
                buttonIsReleased = true;
            }
            switch (currentButtonHolding) { // Note that we use holding here
                case BUTTON_STATUS_UP:
                    if (buzzer_get_volume() < buzzer_get_volume_max()) {
                        buzzer_set_volume(buzzer_get_volume() + 100);
                        buzzer_enable();
                    } else {
                        buzzer_set_volume(buzzer_get_volume_max());
                        buzzer_enable();
                    }
                    break;
                case BUTTON_STATUS_DOWN:
                    if (buzzer_get_volume() > buzzer_get_volume_min()) {
                        buzzer_set_volume(buzzer_get_volume() - 100);
                    } else {
                        buzzer_set_volume(buzzer_get_volume_min());
                        buzzer_disable();
                    }
                    break;
                default:
                    switch (currentButtonPressed) {
                        case BUTTON_STATUS_RIGHT:
                            buzzer_sound_accept();
                            buzzer_store_settings();
                            newMenu = SELECCION_MENU_CONFIG;
                            break;
                        case BUTTON_STATUS_LEFT:
                            buzzer_set_volume(pendingConfig.volume.previousVolume);
                            if (pendingConfig.volume.previousBuzzerEnabled) {
                                buzzer_enable();
                            } else {
                                buzzer_disable();
                            }
                            newMenu = SELECCION_MENU_CONFIG_VOLUMEN;
                            break;
                    }
                    break;
            }
            break;
        case SELECCION_MENU_CONFIG_DEBUG:
            switch (currentButtonPressed) {
                case BUTTON_STATUS_UP:
                    newMenu = SELECCION_MENU_CONFIG_VOLUMEN;
                    break;
                case BUTTON_STATUS_RIGHT:
                    newMenu = SELECCION_MENU_CONFIG_DEBUG_SOFT_RST_COUNT;
                    break;
                case BUTTON_STATUS_DOWN:
                    newMenu = SELECCION_MENU_CONFIG_WIFI;
                    break;
                case BUTTON_STATUS_LEFT:
                    buzzer_sound_error();
                    break;
            }
            break;
        case SELECCION_MENU_CONFIG_DEBUG_SOFT_RST_COUNT:
            switch (currentButtonPressed) {
                case BUTTON_STATUS_LEFT:
                    newMenu = SELECCION_MENU_CONFIG_DEBUG;
                    break;
                case BUTTON_STATUS_RIGHT:
                    newMenu = SELECCION_MENU_CONFIG_DEBUG_WIFI_SSID;
                    break;
                case BUTTON_STATUS_UP:
                case BUTTON_STATUS_DOWN:
                    buzzer_sound_error();
                    break;
            }
            break;
        case SELECCION_MENU_CONFIG_DEBUG_WIFI_SSID:
            switch (currentButtonPressed) {
                case BUTTON_STATUS_LEFT:
                    newMenu = SELECCION_MENU_CONFIG_DEBUG_SOFT_RST_COUNT;
                    break;
                case BUTTON_STATUS_RIGHT:
                    newMenu = SELECCION_MENU_CONFIG_DEBUG_WIFI_IP;
                    break;
                case BUTTON_STATUS_UP:
                case BUTTON_STATUS_DOWN:
                    buzzer_sound_error();
                    break;
            }
            break;
        case SELECCION_MENU_CONFIG_DEBUG_WIFI_IP:
            switch (currentButtonPressed) {
                case BUTTON_STATUS_LEFT:
                    newMenu = SELECCION_MENU_CONFIG_DEBUG_WIFI_SSID;
                    break;
                case BUTTON_STATUS_RIGHT:
                    newMenu = SELECCION_MENU_CONFIG_DEBUG_FW_VERSION;
                    break;
                case BUTTON_STATUS_UP:
                case BUTTON_STATUS_DOWN:
                    buzzer_sound_error();
                    break;
            }
            break;
        case SELECCION_MENU_CONFIG_DEBUG_FW_VERSION:
            switch (currentButtonPressed) {
                case BUTTON_STATUS_LEFT:
                    newMenu = SELECCION_MENU_CONFIG_DEBUG_WIFI_IP;
                    break;
                case BUTTON_STATUS_RIGHT:
                case BUTTON_STATUS_UP:
                case BUTTON_STATUS_DOWN:
                    buzzer_sound_error();
                    break;
            }
            break;
        case SELECCION_MENU_CONFIG_WIFI:
            switch (currentButtonPressed) {
                case BUTTON_STATUS_UP:
                    newMenu = SELECCION_MENU_CONFIG_DEBUG;
                    break;
                case BUTTON_STATUS_RIGHT:
                    pendingConfig.wifi.enabled = settings.wifiSettings.wifi_enabled;
                    newMenu                    = SELECCION_MENU_CONFIG_WIFI_HABILITAR;
                    break;
                case BUTTON_STATUS_DOWN:
                case BUTTON_STATUS_LEFT:
                    buzzer_sound_error();
                    break;
            }
            break;
        case SELECCION_MENU_CONFIG_WIFI_HABILITAR:
            switch (currentButtonPressed) {
                case BUTTON_STATUS_LEFT:
                    settings.wifiSettings.wifi_enabled = pendingConfig.wifi.enabled;
                    EEPROM_Schedule_Write(0);
                    newMenu = SELECCION_MENU_CONFIG_WIFI;
                    break;
                case BUTTON_STATUS_RIGHT:
                    pendingConfig.wifi.ota_enabled     = settings.wifiSettings.ota_enabled;
                    settings.wifiSettings.wifi_enabled = pendingConfig.wifi.enabled;
                    EEPROM_Schedule_Write(0);
                    newMenu = SELECCION_MENU_CONFIG_WIFI_OTA_HABILITAR;
                    break;
                case BUTTON_STATUS_DOWN:
                case BUTTON_STATUS_UP:
                    pendingConfig.wifi.enabled = !pendingConfig.wifi.enabled;
                    break;
            }
            break;
        case SELECCION_MENU_CONFIG_WIFI_OTA_HABILITAR:
            switch (currentButtonPressed) {
                case BUTTON_STATUS_LEFT:
                    settings.wifiSettings.ota_enabled = pendingConfig.wifi.ota_enabled;
                    EEPROM_Schedule_Write(0);
                    newMenu = SELECCION_MENU_CONFIG_WIFI_HABILITAR;
                    break;
                case BUTTON_STATUS_RIGHT:
                    settings.wifiSettings.ota_enabled = pendingConfig.wifi.ota_enabled;
                    EEPROM_Schedule_Write(0);
                    pendingConfig.wifi.alexa_enabled = settings.alexaSettings.enabled;
                    newMenu = SELECCION_MENU_CONFIG_WIFI_ALEXA_HABILITAR;
                    break;
                case BUTTON_STATUS_DOWN:
                case BUTTON_STATUS_UP:
                    pendingConfig.wifi.ota_enabled = !pendingConfig.wifi.ota_enabled;
                    break;
            }
            break;
        case SELECCION_MENU_CONFIG_WIFI_ALEXA_HABILITAR:
            switch (currentButtonPressed) {
                case BUTTON_STATUS_LEFT:
                    settings.alexaSettings.enabled = pendingConfig.wifi.alexa_enabled;
                    EEPROM_Schedule_Write(0);
                    pendingConfig.wifi.ota_enabled = settings.wifiSettings.ota_enabled;
                    newMenu = SELECCION_MENU_CONFIG_WIFI_OTA_HABILITAR;
                    break;
                case BUTTON_STATUS_RIGHT:
                    settings.alexaSettings.enabled = pendingConfig.wifi.alexa_enabled;
                    EEPROM_Schedule_Write(0);
                    ESP8266Utils_clearWifiNetworksList();
                    newMenu = SELECCION_MENU_CONFIG_WIFI_SSID;
                    break;
                case BUTTON_STATUS_DOWN:
                case BUTTON_STATUS_UP:
                    pendingConfig.wifi.alexa_enabled = !pendingConfig.wifi.alexa_enabled;
                    break;
            }
            break;
        case SELECCION_MENU_CONFIG_WIFI_SSID: {
            // In this menu, an async wifi scan is performed. And we start to do RSSI avg on each
            // SSID. We display the SSID in a list sorted by RSSI, first the strongest.
            // Do as much as possible RSSI avg, so we can display the list ASAP, since it's cleared
            // each time we enter this menu.
            ESP8266Utils_startWifiScanIfNeeded();
            ESP8266Utils_checkScanResults();
            static int previousCurrentIndex = 1; // Start at 1 so in the first iteration we can
                                                 // select the first network.
            int countNetworks               = ESP8266Utils_getTrackedNetworkCount();
            int currentIndex                = ESP8266Utils_getIndexBySsid(pendingConfig.wifi.ssid);
            if ((currentIndex < 0) && (countNetworks > 0) && (previousCurrentIndex > 0)) {
                currentIndex = previousCurrentIndex - 1;
            } else if (currentIndex < 0) {
                currentIndex = 0;
            }
            previousCurrentIndex = currentIndex;

            ESP8266Utils_getSsidAtIndex(currentIndex, pendingConfig.wifi.ssid);

            switch (currentButtonPressed) {
                case BUTTON_STATUS_UP:
                    if (currentIndex > 0) {
                        currentIndex--;
                    }
                    ESP8266Utils_getSsidAtIndex(currentIndex, pendingConfig.wifi.ssid);
                    break;
                case BUTTON_STATUS_RIGHT:
                    pendingConfig.wifi.password = "";
                    newMenu                     = SELECCION_MENU_CONFIG_WIFI_PASSWORD;
                    break;
                case BUTTON_STATUS_DOWN:
                    if (currentIndex < (countNetworks - 1)) {
                        currentIndex++;
                    }
                    ESP8266Utils_getSsidAtIndex(currentIndex, pendingConfig.wifi.ssid);
                    break;
                case BUTTON_STATUS_LEFT:
                    pendingConfig.wifi.alexa_enabled = settings.alexaSettings.enabled;
                    newMenu = SELECCION_MENU_CONFIG_WIFI_ALEXA_HABILITAR;
                    break;
            }
            break;
        }
        case SELECCION_MENU_CONFIG_WIFI_PASSWORD: {
            static uint8_t previousButtonHolding = BUTTON_STATUS_NONE;

            unsigned long now = millis();

            if ((previousButtonHolding != currentButtonHolding)
                && (currentButtonHolding != BUTTON_STATUS_NONE)) {
                buttonHoldingTimeMs   = now;
                previousButtonHolding = currentButtonHolding;
            } else if (
                    (previousButtonHolding != currentButtonHolding)
                    && (currentButtonHolding == BUTTON_STATUS_NONE)) {
                if ((now - buttonHoldingTimeMs) >= LCD_HOLDING_TIME_CONFIRM_MS) {
                    if (previousButtonHolding == BUTTON_STATUS_DOWN) {
                        buzzer_sound_accept();
                        ESP8266Utils_connectToWifi(
                                pendingConfig.wifi.ssid,
                                pendingConfig.wifi.password);
                        newMenu = SELECCION_MENU_CONFIG_WIFI_RESULTADO;
                    }
                } else {
                    switch (previousButtonHolding) {
                        case BUTTON_STATUS_LEFT:
                            if (pendingConfig.wifi.password.length() == 0) {
                                newMenu = SELECCION_MENU_CONFIG_WIFI_SSID;
                            } else {
                                pendingConfig.wifi.password.remove(
                                        pendingConfig.wifi.password.length() - 1);
                            }
                            break;
                        case BUTTON_STATUS_UP:
                            if (pendingConfig.wifi
                                        .password[pendingConfig.wifi.password.length() - 1]
                                < '~') {
                                pendingConfig.wifi
                                        .password[pendingConfig.wifi.password.length() - 1]++;
                            }
                            break;
                        case BUTTON_STATUS_DOWN:
                            if (pendingConfig.wifi
                                        .password[pendingConfig.wifi.password.length() - 1]
                                > '!') {
                                pendingConfig.wifi
                                        .password[pendingConfig.wifi.password.length() - 1]--;
                            }
                            break;
                        case BUTTON_STATUS_RIGHT:
                            pendingConfig.wifi.password += 'A';
                            break;
                    }
                }
                previousButtonHolding = currentButtonHolding;
            }
            break;
        }
        case SELECCION_MENU_CONFIG_WIFI_RESULTADO: {
            switch (currentButtonPressed) {
                case BUTTON_STATUS_RIGHT:
                    if (ESP8266Utils_isWifiConnected()) {
                        buzzer_sound_accept();
                        strlcpy(settings.wifiSettings.ssid_sta,
                                pendingConfig.wifi.ssid.c_str(),
                                sizeof(settings.wifiSettings.ssid_sta));
                        strlcpy(settings.wifiSettings.password_sta,
                                pendingConfig.wifi.password.c_str(),
                                sizeof(settings.wifiSettings.password_sta));
                        EEPROM_Schedule_Write(0);
                        newMenu = SELECCION_MENU_CONFIG_WIFI;
                    } else {
                        buzzer_sound_error();
                    }
                    break;
                case BUTTON_STATUS_LEFT:
                    newMenu = SELECCION_MENU_CONFIG_WIFI_PASSWORD;
                    break;
                case BUTTON_STATUS_DOWN:
                case BUTTON_STATUS_UP:
                    buzzer_sound_error();
                    break;
            }
            break;
        }
    }
    *currentMenu = newMenu;
}

void pantalla_actualizarReloj(String* lcdBuffer) {
    if (ESP8266Utils_isWifiConnected()) {
        *lcdBuffer = LCD_SPECIAL_CHAR_CONNECTED_SYMBOL;
    } else {
        *lcdBuffer = " ";
    }
    *lcdBuffer += "  ";
    time_t now;
    struct tm* timeinfo;
    now      = time(&now) + persistentVars_get_rtcTime().timezoneShift;
    timeinfo = localtime(&now);

    if ((timeinfo->tm_hour) < 10) {
        *lcdBuffer += String('0');
    }
    *lcdBuffer += String(timeinfo->tm_hour);
    *lcdBuffer += String(':');

    if ((timeinfo->tm_min) < 10) {
        *lcdBuffer += String('0');
    }
    *lcdBuffer += String(timeinfo->tm_min);
    *lcdBuffer += String("   ");

    if ((ESP8266Utils_get_errors() & WIFI_ERROR_WEATHER_UPDATE_FAILED_MASK)) {
        *lcdBuffer += "    ";
        *lcdBuffer += LCD_SPECIAL_CHAR_WARNING_SYMBOL;
    } else {
        double temp;
        if (ESP8266Utils_get_TemperatureDegree(&temp)) {
            int t = (int)temp;

            if (t < 0) {
                *lcdBuffer += " <0";
            } else if (t > 50) {
                *lcdBuffer += ">50";
            } else {
                *lcdBuffer += " ";
                if (t < 10) {
                    *lcdBuffer += " "; // leading space for single digit
                }
                *lcdBuffer += String(t);
            }

            *lcdBuffer += (char)223; // degree symbol
            *lcdBuffer += "C";
        } else {
            *lcdBuffer += "     "; // blank when no data
        }
    }

    if ((timeinfo->tm_mday) < 10) {
        *lcdBuffer += String('0');
    }
    *lcdBuffer += String(timeinfo->tm_mday);
    *lcdBuffer += String("/");

    if ((timeinfo->tm_mon + 1) < 10) {
        *lcdBuffer += String('0');
    }
    *lcdBuffer += String(timeinfo->tm_mon + 1);
    *lcdBuffer += String("/");

    *lcdBuffer += String((timeinfo->tm_year) + 1900);
    *lcdBuffer += String("  ");

    int dayofweek = (timeinfo->tm_wday);
    switch (dayofweek) {
        case 0:
            *lcdBuffer += String("Dom.");
            break;
        case 1:
            *lcdBuffer += String("Lun.");
            break;
        case 2:
            *lcdBuffer += String("Mar.");
            break;
        case 3:
            *lcdBuffer += String("Mie.");
            break;
        case 4:
            *lcdBuffer += String("Jue.");
            break;
        case 5:
            *lcdBuffer += String("Vie.");
            break;
        case 6:
            *lcdBuffer += String("Sab.");
            break;
        default:
            *lcdBuffer += String("Err.");
            break;
    }
}

void pantalla_actualizarMenuShutter(String* lcdBuffer, uint8_t currentShutterIndex) {
    String namePersiana[] = { " PERSIANA IZQDA ", "PERSIANA CENTRAL", "PERSIANA DERECHA" };

    *lcdBuffer += namePersiana[currentShutterIndex];
    *lcdBuffer += String("<    ");

    if (shutterGetStatus(currentShutterIndex) == SHUTTER_STATUS_MOVING_UP) {
        *lcdBuffer += LCD_SPECIAL_CHAR_STOP_ARROW;
    } else {
        *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    }

    *lcdBuffer += String("    ");

    if (shutterGetStatus(currentShutterIndex) == SHUTTER_STATUS_MOVING_DOWN) {
        *lcdBuffer += LCD_SPECIAL_CHAR_STOP_ARROW;
    } else {
        *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    }

    *lcdBuffer += String("    >");
}

void pantalla_actualizarMenuConfig(String* lcdBuffer) {
    *lcdBuffer += String(" MENU DE CONFIG ");
    *lcdBuffer += String("<      ");
    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    *lcdBuffer += String("      >");
}

void pantalla_actualizarMenuConfigFechaHora(String* lcdBuffer) {
    *lcdBuffer += String("  CONFIG. HORA  ");
    *lcdBuffer += String("       ");
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    *lcdBuffer += String("      >");
}

void pantalla_actualizarMenuConfigFechaHoraAjuste(String* lcdBuffer) {
    struct tm* timeinfo = localtime(&pendingConfig.timezone.time);

    static unsigned long lastFlashMs = 0;
    static bool flashOn              = false;

    if ((millis() - lastFlashMs) > LCD_SLIDE_OR_FLASH_SPEED_MS) {
        lastFlashMs = millis();
        flashOn     = !flashOn;
    }

    auto printField = [&](int value, unsigned long index, int width) {
        bool visible = (pendingConfig.timezone.whichIncrementIndex != index) || flashOn;
        if (visible) {
            if (value < 10 && width >= 2) {
                *lcdBuffer += '0';
            }
            *lcdBuffer += String(value);
        } else {
            for (int i = 0; i < width; ++i) {
                *lcdBuffer += ' ';
            }
        }
    };

    // Format: hh:mm dd/mm/yyyy
    printField(timeinfo->tm_hour, 0, 2);
    *lcdBuffer += ':';
    printField(timeinfo->tm_min, 1, 2);
    *lcdBuffer += ' ';
    printField(timeinfo->tm_mday, 2, 2);
    *lcdBuffer += '/';
    printField(timeinfo->tm_mon + 1, 3, 2);
    *lcdBuffer += '/';
    printField(timeinfo->tm_year + 1900, 4, 4);

    *lcdBuffer += "<      ";
    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += "      >";
}

void pantalla_actualizarMenuConfigZonaHorariaAjuste(String* lcdBuffer) {
    *lcdBuffer += String("ZONA UTC: ");
    *lcdBuffer += String(pendingConfig.timezone.timezoneShift / 3600);
    *lcdBuffer += String(" h");
    // Add spaces to fill the line.
    while (lcdBuffer->length() < 16) {
        *lcdBuffer += String(" ");
    }
    *lcdBuffer += String("<      ");
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    *lcdBuffer += String("    OK>");
}

void pantalla_actualizarMenuConfigVolumen(String* lcdBuffer) {
    *lcdBuffer += String("CONFIG.  VOLUMEN");
    *lcdBuffer += String("       ");
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    *lcdBuffer += String("      >");
}

void pantalla_actualizarMenuConfigVolumenAjuste(String* lcdBuffer) {
    *lcdBuffer += String("VOLUMEN:  ");
    // If disabled, show a message
    if (!buzzer_is_enabled()) {
        *lcdBuffer += String(" NO");
    } else {
        uint32_t volumePercentage = (buzzer_get_volume() - buzzer_get_volume_min()) * 100
                                  / (buzzer_get_volume_max() - buzzer_get_volume_min());
        *lcdBuffer += String(volumePercentage);
        *lcdBuffer += String(" %");
    }
    // Add spaces to fill the line.
    while (lcdBuffer->length() < 16) {
        *lcdBuffer += String(" ");
    }
    *lcdBuffer += String("<      ");
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    *lcdBuffer += String("    OK>");
}

void pantalla_actualizarMenuConfigDebug(String* lcdBuffer) {
    *lcdBuffer += String("   DEPURACION   ");
    *lcdBuffer += String("       ");
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += String("      >");
}

void pantalla_actualizarMenuConfigDebugSoftRstCount(String* lcdBuffer) {
    *lcdBuffer += String("REINICIOS: ");

    // If the count is greater than 9999, show "9999+".
    uint32_t softResetCount = persistentVars_get_softResetCount();
    if (softResetCount > 9999) {
        *lcdBuffer += String("9999+");
    } else {
        *lcdBuffer += String(softResetCount);
    }
    // Add spaces to fill the line.
    while (lcdBuffer->length() < 16) {
        *lcdBuffer += String(" ");
    }
    *lcdBuffer += String("<              >");
}

void pantalla_actualizarMenuConfigDebugWifiSsid(String* lcdBuffer) {
    *lcdBuffer  = String("WIFI: ");
    *lcdBuffer += _getScrollingText(settings.wifiSettings.ssid_sta, 10);

    if (ESP8266Utils_isWifiConnected()) {
        *lcdBuffer += String("<  CONECTADO   >");
    } else {
        *lcdBuffer += String("< DESCONECTADO >");
    }
}

void pantalla_actualizarMenuConfigDebugWifiIp(String* lcdBuffer) {
    *lcdBuffer += String("IP: ");
    *lcdBuffer += _getScrollingText(ESP8266Utils_getWifiIP(), 12);
    *lcdBuffer += String("<              >");
}

void pantalla_actualizarMenuConfigDebugFwVersion(String* lcdBuffer) {
    // Linea 1: version (con scroll). Linea 2: fecha de compilacion.
    *lcdBuffer += String("VER: ");
    *lcdBuffer += _getScrollingText(FW_VERSION, 11);
    String line2 = String("<") + String(FW_BUILD_DATE);
    while (line2.length() < 16) {
        line2 += String(" ");
    }
    *lcdBuffer += line2.substring(0, 16);
}

void pantalla_actualizarMenuConfigWifi(String* lcdBuffer) {
    *lcdBuffer += String(" CONFIG DE WIFI ");
    *lcdBuffer += String("       ");
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += String("      >");
}

void pantalla_actualizarMenuConfigWifiHabilitar(String* lcdBuffer) {
    if (pendingConfig.wifi.enabled) {
        *lcdBuffer += String("   WIFI : SI    ");
    } else {
        *lcdBuffer += String("   WIFI : NO    ");
    }
    *lcdBuffer += String("<      ");
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    *lcdBuffer += String("      >");
}

void pantalla_actualizarMenuConfigWifiOTAHabilitar(String* lcdBuffer) {
    if (pendingConfig.wifi.ota_enabled) {
        *lcdBuffer += String("  WIFI OTA: SI  ");
    } else {
        *lcdBuffer += String("  WIFI OTA: NO  ");
    }
    *lcdBuffer += String("<      ");
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    *lcdBuffer += String("      >");
}

void pantalla_actualizarMenuConfigWifiAlexaHabilitar(String* lcdBuffer) {
    if (pendingConfig.wifi.alexa_enabled) {
        *lcdBuffer += String("   ALEXA: SI    ");
    } else {
        *lcdBuffer += String("   ALEXA: NO    ");
    }
    *lcdBuffer += String("<      ");
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    *lcdBuffer += String("      >");
}

void pantalla_actualizarMenuConfigWifiPassword(String* lcdBuffer) {
    *lcdBuffer += String("PWD: ");

    // If password is larger than 11 characters, truncate it from the
    // left to right, keeping the last 11 characters.
    String truncatedPassword = pendingConfig.wifi.password;
    if (truncatedPassword.length() > 11) {
        truncatedPassword = truncatedPassword.substring(truncatedPassword.length() - 11);
    }
    *lcdBuffer += truncatedPassword;

    while (lcdBuffer->length() < 16) {
        *lcdBuffer += String(" ");
    }

    const String texts[] = {
        "<      ^^      >", // 0% holding time
        "<     -^^-     >", // 16% holding time
        "<    --^^--    >", // 33% holding time
        "<   ---^^---   >", // 50% holding time
        "<  ----^^----  >", // 66% holding time
        "< -----^^----- >", // 83% holding time
        "<------^^------>"  // 100% holding time
    };
    const unsigned long textsCount = sizeof(texts) / sizeof(texts[0]);

    unsigned long textIndex         = 0;
    const unsigned long holdingTime = millis() - buttonHoldingTimeMs;
    if (buttonHolding() == BUTTON_STATUS_DOWN) {
        textIndex = (holdingTime * textsCount) / LCD_HOLDING_TIME_CONFIRM_MS;
        if (textIndex > textsCount - 1) {
            textIndex = textsCount - 1; // Limit to the last text
        }
    } else {
        textIndex = 0;
    }

    static unsigned long lastFlashMs = 0;
    static bool flashOn              = false;

    if ((millis() - lastFlashMs) > (LCD_SLIDE_OR_FLASH_SPEED_MS / 4)) {
        lastFlashMs = millis();
        flashOn     = !flashOn;
    }

    for (unsigned long i = 0; i < 16; i++) {
        if ((i != 7) && (i != 8)) {
            *lcdBuffer += texts[textIndex][i];
        } else {
            if (textIndex != textsCount - 1) {
                if (i == 7) {
                    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
                } else {
                    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
                }
            } else if (flashOn) {
                *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
            } else {
                *lcdBuffer += ' ';
            }
        }
    }
}

void pantalla_actualizarMenuConfigWifiSsid(String* lcdBuffer) {
    *lcdBuffer += String("SSID:");

    String mySSID         = pendingConfig.wifi.ssid;
    int adjustedSSIDindex = ESP8266Utils_getIndexBySsid(pendingConfig.wifi.ssid);
    if (adjustedSSIDindex < 0) {
        mySSID = "No hay redes";
    }
    *lcdBuffer += _getScrollingText(mySSID, 11);

    // Agregar navegación
    *lcdBuffer += String("<     ");
    *lcdBuffer += LCD_SPECIAL_CHAR_UP_ARROW;
    adjustedSSIDindex++;
    if (adjustedSSIDindex == 0) {
        *lcdBuffer += String("  ");
    } else if (adjustedSSIDindex < 10) {
        *lcdBuffer += String("0");
        *lcdBuffer += String(adjustedSSIDindex);
    } else {
        *lcdBuffer += String(adjustedSSIDindex);
    }
    *lcdBuffer += LCD_SPECIAL_CHAR_DOWN_ARROW;
    *lcdBuffer += String("     >");
}

void pantalla_actualizarMenuConfigWifiResultado(String* lcdBuffer) {
    int porcentaje = ESP8266Utils_getWifiConnectionPercentage();
    if (porcentaje > 100) {
        porcentaje = 100; // Limit to 100%
    }
    if (ESP8266Utils_isWifiConnected()) {
        *lcdBuffer += String("WIFI: CONECTADO ");
        *lcdBuffer += String("<            OK>");
    } else {
        if (porcentaje == 100) {
            *lcdBuffer += String("WIFI:  FALLIDO  ");
        } else {
            *lcdBuffer += String("WIFI:  ESPERE   ");
        }
        *lcdBuffer += String("< [");
        for (int i = 0; i < 10; i++) {
            if (i < (porcentaje / 10)) {
                *lcdBuffer += String("=");
            } else {
                *lcdBuffer += String(" ");
            }
        }
        *lcdBuffer += String("]  ");
    }
}

void pantalla_actualizarMenu(uint8_t selectedMenu) {
    String lcdBuffer = "";
    switch (selectedMenu) {
        case SELECCION_MENU_RELOJ:
            pantalla_actualizarReloj(&lcdBuffer);
            break;
        case SELECCION_MENU_PERSIANA_IZQUIERDA:
            // fall through
        case SELECCION_MENU_PERSIANA_CENTRAL:
            // fall through
        case SELECCION_MENU_PERSIANA_DERECHA: {
            uint8_t currentShutterIndex = (SELECCION_MENU_PERSIANA_TO_INDEX(selectedMenu));
            pantalla_actualizarMenuShutter(&lcdBuffer, currentShutterIndex);
            break;
        }
        case SELECCION_MENU_CONFIG:
            pantalla_actualizarMenuConfig(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_FECHA_HORA:
            pantalla_actualizarMenuConfigFechaHora(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_FECHA_HORA_AJUSTE:
            pantalla_actualizarMenuConfigFechaHoraAjuste(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_ZONA_HORARIA_AJUSTE:
            pantalla_actualizarMenuConfigZonaHorariaAjuste(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_VOLUMEN:
            pantalla_actualizarMenuConfigVolumen(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_VOLUMEN_AJUSTE:
            pantalla_actualizarMenuConfigVolumenAjuste(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_DEBUG:
            pantalla_actualizarMenuConfigDebug(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_DEBUG_SOFT_RST_COUNT:
            pantalla_actualizarMenuConfigDebugSoftRstCount(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_DEBUG_WIFI_SSID:
            pantalla_actualizarMenuConfigDebugWifiSsid(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_DEBUG_WIFI_IP:
            pantalla_actualizarMenuConfigDebugWifiIp(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_DEBUG_FW_VERSION:
            pantalla_actualizarMenuConfigDebugFwVersion(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_WIFI:
            pantalla_actualizarMenuConfigWifi(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_WIFI_HABILITAR:
            pantalla_actualizarMenuConfigWifiHabilitar(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_WIFI_OTA_HABILITAR:
            pantalla_actualizarMenuConfigWifiOTAHabilitar(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_WIFI_ALEXA_HABILITAR:
            pantalla_actualizarMenuConfigWifiAlexaHabilitar(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_WIFI_SSID:
            pantalla_actualizarMenuConfigWifiSsid(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_WIFI_PASSWORD:
            pantalla_actualizarMenuConfigWifiPassword(&lcdBuffer);
            break;
        case SELECCION_MENU_CONFIG_WIFI_RESULTADO:
            pantalla_actualizarMenuConfigWifiResultado(&lcdBuffer);
            break;
    }
    pantalla_sendLcdBuffer(lcdBuffer);
}

void pantalla_actualizar(bool showClock, uint8_t wantedMenu) {
    bool isNtpReady = rtc_on_sync();

    // 1) explicit clock request: always show if NTP is ready
    if ((wantedMenu == SELECCION_MENU_RELOJ) && isNtpReady) {
        pantalla_actualizarMenu(SELECCION_MENU_RELOJ);
        return;
    }

    // 2) periodic clock refresh if allowed and NTP is ready
    if (showClock && isNtpReady) {
        static unsigned long lastClockUpdate = 0;
        unsigned long now                    = millis();
        if ((now - lastClockUpdate) >= LCD_CLOCK_UPDATE_INTERVAL_MS) {
            lastClockUpdate = now;
            pantalla_actualizarMenu(SELECCION_MENU_RELOJ);
        }
        return;
    }

    // 3) normal menus (valid and not clock)
    if (wantedMenu < SELECCION_MENU_MAX && (wantedMenu != SELECCION_MENU_RELOJ)) {
        pantalla_actualizarMenu(wantedMenu);
    }
}

