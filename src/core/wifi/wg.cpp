bool isConnectedWireguard = false;
#ifndef LITE_VERSION
#include "wg.h"
#include "core/display.h"
#include "core/sd_functions.h"
#include "core/utils.h"
#include "core/wifi/wifi_common.h"
#include <WireGuard-ESP32.h>
#include <globals.h>

char private_key[45];
IPAddress local_ip;
char public_key[45];
char endpoint_address[64];
int endpoint_port = 31337;

static constexpr const uint32_t UPDATE_INTERVAL_MS = 5000;

static WireGuard wg;

/*********************************************************************
**  Function: parse_config_file
**  parses wireguard config file wg.conf
**********************************************************************/
void parse_config_file(File configFile) {
    String line;

    while (configFile.available()) {
        line = configFile.readStringUntil('\n');
        line.trim();

        if (line.startsWith("[Interface]") || line.isEmpty() || line.startsWith("#")) {
            // Skip [Interface], empty lines, or comments
            continue;
        } else if (line.indexOf('=') != -1) {
            String key = line.substring(0, line.indexOf('='));
            String value = line.substring(line.indexOf('=') + 1);
            key.trim();
            value.trim();

            if (key.equalsIgnoreCase("PrivateKey")) {
                strncpy(private_key, value.c_str(), sizeof(private_key) - 1);
                private_key[sizeof(private_key) - 1] = '\0';
            } else if (key.equalsIgnoreCase("Address")) {
                Serial.println("Local IP: " + value);
                int slashIndex = value.indexOf('/');
                if (slashIndex != -1) {
                    local_ip.fromString(value.substring(0, slashIndex));
                } else {
                    local_ip.fromString(value);
                }
            } else if (key.equalsIgnoreCase("PublicKey")) {
                Serial.println("Public Key: " + value);
                strncpy(public_key, value.c_str(), sizeof(public_key) - 1);
                public_key[sizeof(public_key) - 1] = '\0';
            } else if (key.equalsIgnoreCase("Endpoint")) {
                int colonIndex = value.lastIndexOf(':');
                if (colonIndex != -1) {
                    strncpy(endpoint_address, value.substring(0, colonIndex).c_str(), sizeof(endpoint_address) - 1);
                    endpoint_address[sizeof(endpoint_address) - 1] = '\0';
                    Serial.println("Endpoint Address: " + String(endpoint_address));
                    endpoint_port = value.substring(colonIndex + 1).toInt();
                    Serial.println("Endpoint Port: " + String(endpoint_port));
                }
            }
        }
    }

    Serial.println("Closing file!");
    configFile.close();
}

/*********************************************************************
**  Function: read_and_parse_file
**  tries to open file wg.conf on local SD
**********************************************************************/
bool read_and_parse_file() {
    if (!setupSdCard()) {
        sdcardMounted = false;
        displayError("Cartao SD ausente", true);
        return false;
    }

    File file = SD.open("/wg.conf");
    if (!file) {
        tft.fillScreen(willyConfig.bgColor);
        tft.setCursor(0, 0);

        tft.setTextColor(TFT_RED, willyConfig.bgColor);
        Serial.println("Failed to open wg.conf file");
        // tft.println("No wg.conf file\nfound on\nthe SD");
        displayRedStripe("No wg.conf file", TFT_RED, willyConfig.priColor);
        tft.setTextColor(willyConfig.priColor, willyConfig.bgColor);
        delay(6000);
        return false;
    }

    Serial.println("Readed config file!");

    Serial.println("Found file!");
    parse_config_file(file);
    return true;
}

/*********************************************************************
**  Function: wg_setup
**  connect to wireguard tunnel
**********************************************************************/
void wg_setup() {
    if (!wifiConnected) wifiConnectMenu();
    if (!wifiConnected) return;

    private_key[0] = public_key[0] = endpoint_address[0] = '\0';
    local_ip = IPAddress();
    if (!read_and_parse_file()) return;
    if (strlen(private_key) != 44 || strlen(public_key) != 44 || !endpoint_address[0] || endpoint_port <= 0 ||
        endpoint_port > 65535 || local_ip == IPAddress()) {
        displayError("wg.conf incompleto", true);
        return;
    }

    // The handshake carries a timestamp and the server refuses one older than the last it saw
    if (!clock_set && !updateClockTimezone()) {
        displayError("Sem hora certa: NTP nao respondeu", true);
        return;
    }

    displayInfo("Iniciando WireGuard...");
    wg.end();
    isConnectedWireguard = wg.begin(local_ip, private_key, endpoint_address, public_key, endpoint_port);
    if (!isConnectedWireguard) {
        displayError("Falha ao iniciar o tunel", true);
        return;
    }
    // begin() only creates the interface, it does not wait for the server
    displayInfo("Tunel criado: " + local_ip.toString() + ". Servidor nao verificado", true);
    tft.fillScreen(willyConfig.bgColor);
}
#endif
