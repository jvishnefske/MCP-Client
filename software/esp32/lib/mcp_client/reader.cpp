#include "reader.h"

#include <string.h>



bool Reader::init() {
    mfrc522.PCD_Init();     // Init MFRC522
    mfrc522.PCD_DumpVersionToSerial();  // Show details of PCD - MFRC522 Card Reader details
    ESP_LOGD(LOG_TAG, "Scan PICC to see UID, SAK, type, and data blocks...");
    return true;
}


uint8_t Reader::poll(uint8_t* uid, size_t capacity) {
    // Look for new cards
    if ( ! mfrc522.PICC_IsNewCardPresent()) {
        return 0;
    }
    ESP_LOGD(LOG_TAG, "NEW CARD");

    // Select one of the cards
    if ( ! mfrc522.PICC_ReadCardSerial()) {
        return 0;
    }
    ESP_LOGD(LOG_TAG, "READ SERIAL");
    ESP_LOGD(LOG_TAG, "%d-byte UID", mfrc522.uid.size);
    // UIDs are binary: strncpy stopped at the first 0x00 byte, so cards that
    // differ only after a zero byte read as the same UID.
    size_t size = mfrc522.uid.size;
    if (size > capacity) {
        size = capacity;
    }
    memset(uid, 0, capacity);
    memcpy(uid, mfrc522.uid.uidByte, size);
    return static_cast<uint8_t>(size);
    // // Dump debug info about the card; PICC_HaltA() is automatically called
    // mfrc522.PICC_DumpToSerial(&(mfrc522.uid));
}