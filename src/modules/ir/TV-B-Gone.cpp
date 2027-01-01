/*
Last Updated: 24/01/2026
By: Ninja-Jr
Optimizations for speed while maintaining 100% compatibility

------------------------------------------------------------
LICENSE:
------------------------------------------------------------
Distributed under Creative Commons 2.5 -- Attribution & Share Alike

*/

#include "TV-B-Gone.h"
#include "WORLD_IR_CODES.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/settings.h"
#include "core/utils.h"
#include "ir_utils.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

// The TV-B-Gone for Arduino can use either the EU (European Union) or the NA (North America) database of
// POWER CODES EU is for Europe, Middle East, Australia, New Zealand, and some countries in Africa and South
// America NA is for North America, Asia, and the rest of the world not covered by EU

// Two regions!
#define NA 1 // set by a HIGH on REGIONSWITCH pin
#define EU 0 // set by a LOW on REGIONSWITCH pin

// Lets us calculate the size of the NA/EU databases
#define NUM_ELEM(x) (sizeof(x) / sizeof(*(x)));

// set define to 0 to turn off debug output
#define DEBUG 0
#define DEBUGP(x)                                                                                            \
    if (DEBUG == 1) { x; }

uint8_t read_bits(uint8_t count);
extern const IrCode *const NApowerCodes[];
extern const IrCode *const EUpowerCodes[];
uint8_t num_NAcodes = NUM_ELEM(NApowerCodes);
uint8_t num_EUcodes = NUM_ELEM(EUpowerCodes);
uint8_t bitsleft_r = 0;
uint8_t bits_r = 0;
uint8_t code_ptr;
volatile const IrCode *powerCode;

// Semaphore for thread-safe IR transmission - protects IR LED pin access
static SemaphoreHandle_t ir_tx_mutex = NULL;

// Optimized bit reading - combines shift and bit test in single operation
uint8_t read_bits(uint8_t count) {
    uint8_t tmp = 0;

    while (count--) {
        if (bitsleft_r == 0) {
            bits_r = powerCode->codes[code_ptr++];
            bitsleft_r = 8;
        }
        // Shift and OR in one go - faster than separate operations
        tmp = (tmp << 1) | ((bits_r >> --bitsleft_r) & 1);
    }
    return tmp;
}

uint8_t i, num_codes;
uint8_t region;

void checkIrTxPin() {
    const std::vector<std::pair<String, int>> pins = {IR_TX_PINS};
    int count = 0;
    for (auto pin : pins) {
        if (pin.second == willyConfigPins.irTx) count++;
    }
    if (count > 0) return;
    else gsetIrTxPin(true);
}

// Mutex setup - one-time initialization
bool init_ir_tx_mutex() {
    if (ir_tx_mutex == NULL) {
        ir_tx_mutex = xSemaphoreCreateMutex();
        if (ir_tx_mutex == NULL) {
            return false;
        }
    }
    return true;
}

void lock_ir_tx() {
    if (ir_tx_mutex != NULL) {
        xSemaphoreTake(ir_tx_mutex, portMAX_DELAY);
    }
}

void unlock_ir_tx() {
    if (ir_tx_mutex != NULL) {
        xSemaphoreGive(ir_tx_mutex);
    }
}

void StartTvBGone() {
    if (!init_ir_tx_mutex()) {
        displayRedStripe("Falha init Mutex");
        delay(2000);
        return;
    }

    if (!irNeedsLed()) return;
#ifdef USE_BOOST
    PPM.enableOTG();
#endif
    checkIrTxPin();
    WillyIRsend irsend;
    irsend.begin();

    // determine region
    options = {
        {"Regiao NA", [&]() { region = NA; }},
        {"Regiao EU", [&]() { region = EU; }},
    };
    addOptionToMainMenu();

    bool chosen = loopOptions(options) != -1 && !returnToMenu;
    std::vector<uint16_t> rawData(2 * UINT8_MAX); // numpairs has 8 bits

    if (chosen) {
        if (region) num_codes = num_NAcodes;
        else num_codes = num_EUcodes;

        bool endingEarly = false; // will be set to true if the user presses the button during code-sending

        check(SelPress);
        for (i = 0; i < num_codes; i++) {
            // Lock only during IR transmission - allows button checks to run while waiting
            lock_ir_tx();

            if (region == NA) powerCode = NApowerCodes[i];
            else powerCode = EUpowerCodes[i];

            const uint8_t freq = powerCode->timer_val;
            const uint8_t numpairs = powerCode->numpairs;
            const uint8_t bitcompression = powerCode->bitcompression;

            // For EACH pair in this code....
            code_ptr = 0;
            for (uint8_t k = 0; k < numpairs; k++) {
                uint16_t ti;
                ti = (read_bits(bitcompression)) * 2;

                // Direct calculation - skips temp variable for speed
                rawData[k * 2] = powerCode->times[ti] * 10;        // offtime * 10
                rawData[(k * 2) + 1] = powerCode->times[ti + 1] * 10; // ontime * 10
            }

            // Update progress every 5 codes instead of every code - reduces UI overhead
            if (i % 5 == 0) {
                progressHandler(i, num_codes);
            }

            irsend.sendRaw(rawData.data(), (numpairs * 2), freq);
            unlock_ir_tx();  // Release mutex immediately so other tasks can run
            bitsleft_r = 0;

            delay(205); // silence between codes

            if (check(EscPress)) {
                endingEarly = true;
                break;
            }
            if (check(SelPress)) // Pause TV-B-Gone
            {
                while (check(SelPress)) {
                    vTaskDelay(10 / portTICK_PERIOD_MS);
                }
                displayTextLine("Pausado");

                while (!check(SelPress)) { // If Presses Select again, continues
                    if (check(EscPress)) {
                        endingEarly = true;
                        break;
                    }
                    vTaskDelay(10 / portTICK_PERIOD_MS);
                }
                while (check(SelPress)) {
                    vTaskDelay(10 / portTICK_PERIOD_MS);
                }
                if (endingEarly) break; // Cancels  TV-B-Gone
                displayTextLine("Rodando, Aguarde");
            }

        } // end of POWER code for loop


        if (endingEarly == false) {
            progressHandler(num_codes, num_codes);
            displayTextLine("Todos codigos env!");
            delay(1300);
        } else {
            displayRedStripe("Usuario Parou");
            delay(2000);
        }

        // turnoff LED
        irsend.end();

#ifdef USE_BOOST

        /// DISABLE 5V OUTPUT
        PPM.disableOTG();
#endif
    }
} // end of sendAllCodes
