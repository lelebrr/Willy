/**
 * @file chameleon.h
 * @author Rennan Cockles (https://github.com/rennancockles)
 * @brief Emulate tags using a Chameleon device
 * @version 0.1
 * @date 2024-10-09
 */

#ifndef __CHAMELEON_H__
#define __CHAMELEON_H__
#include <chameleonUltra.h>
#include <set>

class Chameleon {
public:
    typedef struct {
        String uid;
        String bcc;
        String sak;
        String atqa;
        String piccType;
    } PrintableUID;

    typedef struct {
        String tagType;
        String uid;
    } ScanResult;

    enum AppMode {
        BATTERY_INFO_MODE,
        FACTORY_RESET_MODE,
        CHANGE_SLOT_MODE,
        CYCLE_SLOTS_MODE,

        LF_READ_MODE,
        LF_SCAN_MODE,
        LF_CLONE_MODE,
        LF_EMULATION_MODE,
        LF_SAVE_MODE,
        LF_LOAD_MODE,
        LF_CUSTOM_UID_MODE,

        HF_READ_MODE,
        HF_SCAN_MODE,
        HF_EMULATION_MODE,
        HF_SAVE_MODE,
        HF_LOAD_MODE,
        HF_CLONE_MODE,
        HF_WRITE_MODE,
        HF_CUSTOM_UID_MODE,

        FULL_SCAN_MODE,
    };

    /////////////////////////////////////////////////////////////////////////////////////
    // Constructor
    /////////////////////////////////////////////////////////////////////////////////////
    Chameleon();
    ~Chameleon();

    /////////////////////////////////////////////////////////////////////////////////////
    // Life Cycle
    /////////////////////////////////////////////////////////////////////////////////////
    void setup();
    void loop();
    bool connect();

private:
    ChameleonUltra chmUltra = ChameleonUltra(true);
    ChameleonUltra::LfTag lfTagData;
    ChameleonUltra::HfTag hfTagData;
    AppMode currentMode = BATTERY_INFO_MODE;
    PrintableUID printableHFUID;
    String printableLFUID;
    bool _lf_read_uid = false;
    bool _hf_read_uid = false;
    bool _battery_set = false;
    bool pageReadSuccess = false;
    uint32_t _lastReadTime = 0;
    String strAllPages = "";
    int totalPages = 0;
    int dataPages = 0;
    std::set<String> _scanned_set;
    std::vector<ScanResult> _scanned_tags;

    /////////////////////////////////////////////////////////////////////////////////////
    // State management
    /////////////////////////////////////////////////////////////////////////////////////
    void addOptionSetMode(const char *name, AppMode mode);
    void selectMode();
    void setMode(AppMode mode);

    /////////////////////////////////////////////////////////////////////////////////////
    // Display functions
    /////////////////////////////////////////////////////////////////////////////////////
    void displayBanner();
    void dumpHFCardDetails();
    void dumpScanResults();

    /////////////////////////////////////////////////////////////////////////////////////
    // Operations
    /////////////////////////////////////////////////////////////////////////////////////
    void readLFTag();
    void scanLFTags();
    void cloneLFTag();
    void customLFUid();
    void emulateLF();
    void saveFileLF();
    void loadFileLF();

    void readHFTag();
    void scanHFTags();
    void cloneHFTag();
    void writeHFData();
    void customHFUid();
    void emulateHF();
    void saveFileHF();
    void loadFileHF();

    void fullScanTags();

    void getBatteryInfo();
    void factoryReset();
    void changeActiveSlot();
    void cycleSlots();

    /////////////////////////////////////////////////////////////////////////////////////
    // Helpers
    /////////////////////////////////////////////////////////////////////////////////////
    void formatLFUID();
    bool parseLFUID();
    bool writeFileLF(String filename);
    bool readFileLF();

    void formatHFData();
    bool parseHFData();
    bool writeFileHF(String filename);
    bool readFileHF();
    bool readHFDataBlocks();
    void addPage(int page, const uint8_t *data, int size);
    bool findKey(uint8_t block);
    bool readMifareClassicDataBlocks();
    bool readMifareUltralightDataBlocks();
    bool writeHFDataBlocks();

    uint8_t selectSlot();
    bool isMifareClassic(byte sak);
    void saveScanResult();
    void delayWithReturn(uint32_t ms);
};

#endif
