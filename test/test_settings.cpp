// FlashSettings: key / value log on two flash pages, compaction, power cuts.

#include <string.h>

#include <string>
#include <vector>

#include "rf32/storage/settings.h"
#include "test_common.h"

using namespace rf32;
using rf32::storage::FlashSettings;
using rf32::hal::RamFlash;

namespace test {

namespace {

std::string value(const FlashSettings &settings, const char *key) {
    char out[storage::Settings::kMaxValueLength + 1];
    return settings.get(key, out, sizeof(out)) == kSuccess ? std::string(out) : std::string("<none>");
}

void countKey(const char *, const char *, void *context) {
    ++*static_cast<int *>(context);
}

void testBasics() {
    RamFlash flash(512);
    FlashSettings settings(flash);
    char out[8];
    check(settings.set("a", "1") == kInvalidState, "settings", "not loaded");
    check(settings.load() == kSuccess, "settings", "load blank flash");
    check(settings.get("missing", out, sizeof(out)) == kNoData, "settings", "missing key");
    check(settings.set("mqtt_host", "192.168.10.100") == kSuccess, "settings", "set");
    check(value(settings, "mqtt_host") == "192.168.10.100", "settings", "get");
    check(settings.get("mqtt_host", out, sizeof(out)) == kInvalidParameters, "settings", "small buffer");
    check(settings.setInt32("rts_1A2B3C", 42) == kSuccess && settings.getInt32("rts_1A2B3C") == 42, "settings",
          "int32");
    check(settings.getInt32("mqtt_host", -1) == -1, "settings", "int32 of a non-number");
    check(settings.set("mqtt_host", "broker") == kSuccess && value(settings, "mqtt_host") == "broker", "settings",
          "overwrite");
    check(settings.set("empty", "") == kSuccess && value(settings, "empty") == "", "settings", "empty value");
    check(settings.remove("empty") == kSuccess && !settings.has("empty"), "settings", "remove");

    char longKey[40];
    memset(longKey, 'k', sizeof(longKey));
    longKey[32] = '\0';
    check(settings.set(longKey, "x") == kInvalidParameters, "settings", "key too long");
    check(settings.set("", "x") == kInvalidParameters, "settings", "empty key");

    int count = 0;
    settings.forEach(countKey, &count);
    check(count == 2, "settings", "forEach current keys");

    // Reload from the same flash
    FlashSettings reloaded(flash);
    check(reloaded.load() == kSuccess, "settings reload", "load");
    check(value(reloaded, "mqtt_host") == "broker" && reloaded.getInt32("rts_1A2B3C") == 42 &&
              !reloaded.has("empty"),
          "settings reload", "values");

    check(reloaded.clear() == kSuccess && !reloaded.has("mqtt_host"), "settings", "clear");
    FlashSettings afterClear(flash);
    afterClear.load();
    check(!afterClear.has("mqtt_host") && !afterClear.has("rts_1A2B3C"), "settings", "clear persists");
}

void testCompaction() {
    RamFlash flash(256);
    FlashSettings settings(flash);
    settings.load();
    settings.set("name", "pool");
    // Many updates of one key: the log wraps over the two pages many times
    for (int i = 0; i < 2000; ++i) {
        if (settings.setInt32("counter", i) != kSuccess) {
            check(false, "settings compaction", "write failed");
            return;
        }
        check(settings.usedBytes() <= 256, "settings compaction", "page bound");
    }
    check(settings.getInt32("counter") == 1999 && value(settings, "name") == "pool", "settings compaction",
          "values kept");
    FlashSettings reloaded(flash);
    reloaded.load();
    check(reloaded.getInt32("counter") == 1999 && value(reloaded, "name") == "pool", "settings compaction",
          "values after reload");

    // Too much data for one page
    RamFlash small(64);
    FlashSettings full(small);
    full.load();
    check(full.set("big", "0123456789012345678901234567890123456789012345678901234567890") == kFull,
          "settings full", "rejected");
}

// Cut the power after every possible number of written bytes, during plain writes and during
// compactions: after a reboot each key holds its old or its new value, never nothing.
void testPowerCuts() {
    int failuresBefore = failures;
    for (size_t cut = 0; cut < 400; ++cut) {
        RamFlash flash(128);
        {
            FlashSettings settings(flash);
            settings.load();
            settings.set("keep", "stable");
            for (int i = 0; i < 6; ++i) {
                settings.setInt32("rts_1A2B3C", 100 + i);
            }
            flash.cutPowerAfter(cut);
            for (int i = 6; i < 20; ++i) {
                if (settings.setInt32("rts_1A2B3C", 100 + i) != kSuccess) {
                    break;
                }
            }
        }
        flash.restorePower();

        FlashSettings rebooted(flash);
        check(rebooted.load() == kSuccess, "settings power cut", "load");
        const int32_t code = rebooted.getInt32("rts_1A2B3C", -1);
        check(code >= 105 && code <= 119, "settings power cut", "counter kept");
        check(value(rebooted, "keep") == "stable", "settings power cut", "other key kept");
        check(rebooted.setInt32("rts_1A2B3C", code + 1) == kSuccess && rebooted.getInt32("rts_1A2B3C") == code + 1,
              "settings power cut", "writable after reboot");
        if (failures != failuresBefore) {
            printf("     (power cut after %u bytes)\n", static_cast<unsigned>(cut));
            return;
        }
    }
}

// EEPROM-like memory: any byte value can be written, every byte write is counted (wear).
class FakeEeprom : public hal::ByteMemoryFlash {
public:
    explicit FakeEeprom(size_t pageSize) : ByteMemoryFlash(pageSize), bytes(2 * pageSize, 0x00) {}

    std::vector<uint8_t> bytes;  // A new EEPROM is not 0xFF everywhere
    size_t byteWrites{0};
    size_t commits{0};

protected:
    uint8_t readByte(size_t address) const override { return bytes[address]; }
    void writeByte(size_t address, uint8_t value) override {
        bytes[address] = value;
        ++byteWrites;
    }
    Result commit() override {
        ++commits;
        return kSuccess;
    }
};

void testByteMemoryFlash() {
    FakeEeprom eeprom(128);
    uint8_t data[2] = {0x0F, 0xF0};
    check(eeprom.erasePage(0) == kSuccess && eeprom.bytes[0] == 0xFF && eeprom.bytes[127] == 0xFF &&
              eeprom.bytes[128] == 0x00,
          "eeprom flash", "erase one page");
    eeprom.write(0, data, 2);
    uint8_t second = 0x3C;
    eeprom.write(0, &second, 1);
    check(eeprom.bytes[0] == (0x0F & 0x3C) && eeprom.bytes[1] == 0xF0, "eeprom flash", "writes only clear bits");
    const size_t before = eeprom.byteWrites;
    uint8_t same = 0xFF;
    eeprom.write(1, &same, 1);
    eeprom.erasePage(1);
    eeprom.erasePage(1);
    check(eeprom.byteWrites == before + 128, "eeprom flash", "unchanged bytes not written");
    check(eeprom.write(250, data, 8) == kInvalidParameters && eeprom.erasePage(2) == kInvalidParameters,
          "eeprom flash", "bounds");

    // FlashSettings on it: values, reload, many updates
    FakeEeprom memory(256);
    FlashSettings settings(memory);
    check(settings.load() == kSuccess && settings.set("name", "pool") == kSuccess, "eeprom settings", "set");
    for (int i = 0; i < 300; ++i) {
        settings.setInt32("rts_1A2B3C", i);
    }
    FlashSettings reloaded(memory);
    reloaded.load();
    check(reloaded.getInt32("rts_1A2B3C") == 299 && value(reloaded, "name") == "pool", "eeprom settings",
          "values after reload");
    check(memory.commits > 0, "eeprom settings", "commit called");
}

}  // namespace

void runSettingsTests() {
    testBasics();
    testCompaction();
    testPowerCuts();
    testByteMemoryFlash();
}

}  // namespace test
