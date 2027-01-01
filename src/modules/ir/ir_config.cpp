/**
 * @file ir_config.cpp
 * @brief Guarda a configuracao do infravermelho na memoria interna (NVS).
 */
#include "ir_config.h"
#include <Preferences.h>

static constexpr const char *IR_CONFIG_KEY = "cfg1";

void IRConfig::save() const {
    Preferences prefs;
    if (!prefs.begin("willy_ir", false)) return;
    prefs.putBytes(IR_CONFIG_KEY, this, sizeof(*this));
    prefs.end();
}

IRConfig &irConfiguration() {
    static IRConfig config;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        Preferences prefs;
        if (prefs.begin("willy_ir", true)) {
            IRConfig saved;
            if (prefs.getBytes(IR_CONFIG_KEY, &saved, sizeof(saved)) == sizeof(saved)) config = saved;
            prefs.end();
        }
    }
    return config;
}
