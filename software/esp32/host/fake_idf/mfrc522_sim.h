// A register-level model of the NXP MFRC522 on the fake SPI bus, with ISO/IEC 14443-A cards
// (MIFARE Classic and Ultralight) in its field. Written from the MFRC522 datasheet (rev. 3.9,
// sections 8.1.2, 9 and 10) and ISO/IEC 14443-3, independently of lib/cpp_tools/MFRC522.
// Crypto1 is not modelled: after a successful MFAuthent the card answers in clear.
#ifndef FAKE_IDF_MFRC522_SIM_H
#define FAKE_IDF_MFRC522_SIM_H

#include <array>
#include <cstddef>
#include <span>
#include <cstdint>
#include <functional>
#include <map>
#include <vector>

namespace fake_idf {

// ISO/IEC 14443-3 CRC_A (preset 0x6363), low byte first.
std::array<uint8_t, 2> crc_a(std::span<const uint8_t> data);

struct picc_reply {
    bool timeout = false;        // nothing received before the timer ran out
    std::vector<uint8_t> data;   // bytes received (into the FIFO)
    uint8_t last_bits = 0;       // valid bits in the last byte, 0 = all 8 (ControlReg RxLastBits)
    uint8_t error = 0;           // ErrorReg value
    uint8_t coll = 0;            // CollReg value (bits 5..0)
};

// What a test sets up and observes on a card.
struct card_profile {
    enum class kind { mifare_classic, mifare_ultralight };
    enum class state { idle, ready, active, halt };

    std::vector<uint8_t> uid;
    uint8_t sak = 0;
    kind type = kind::mifare_classic;
    std::array<uint8_t, 2> atqa = {0x04, 0x00};
    std::map<uint8_t, std::array<uint8_t, 16>> blocks;            // Classic: block -> data
    std::map<uint8_t, std::array<uint8_t, 4>> pages;              // Ultralight: page -> data
    uint8_t ultralight_pages = 16;                                // reads at or past this page are NAKed
    std::map<uint8_t, std::array<uint8_t, 6>> sector_keys;        // default FFFFFFFFFFFF
    std::vector<uint8_t> unreadable_blocks;                       // NAKed even when authenticated
    // A second card in the field: the first ANTICOLLISION of cascade level 1 gets this CollReg value
    // and ErrorReg CollErr (0 = no collision).
    uint8_t collision_coll_reg = 0;

    state current = state::idle;
    int halts = 0;
};

class iso14443a_card : public card_profile {
public:
    iso14443a_card(std::vector<uint8_t> uid, uint8_t sak, kind type);

    // What the card answers to a frame (tx_last_bits: valid bits in the frame's last byte, 0 = 8).
    picc_reply respond(const std::vector<uint8_t>& frame, uint8_t tx_last_bits);
    // MFRC522 MFAuthent: true when key matches the sector's key A and the UID bytes are this card's.
    bool authenticate(uint8_t command, uint8_t block, std::span<const uint8_t> key, std::span<const uint8_t> uid4);

private:
    std::array<uint8_t, 5> level_bytes(int level) const;  // 4 UID/CT bytes + BCC
    int levels() const;
    picc_reply request(uint8_t cmd);
    picc_reply select_or_anticollision(const std::vector<uint8_t>& frame);
    picc_reply read_block(uint8_t address) const;
    bool authenticated_ = false;
    int authenticated_sector_ = -1;
    bool collided_ = false;
};

// What a test sets up and observes on the reader chip.
struct reader_profile {
    // The card in the field, or nullptr for none (every transceive times out).
    iso14443a_card* card = nullptr;
    // Replaces the card for scripted exchanges; return a reply for each transceived frame.
    std::function<picc_reply(const std::vector<uint8_t>& frame, uint8_t tx_last_bits)> script;

    uint8_t version = 0x92;
    bool crc_unit_works = true;    // false: CalcCRC never raises CRCIRq
    bool irq_dead = false;         // true: ComIrqReg always reads 0 (no interrupt ever arrives)
    bool power_down = false;       // true: CommandReg's PowerDown bit still reads set twice after a soft reset

    std::array<std::byte, 64> regs{};
    std::vector<std::vector<uint8_t>> transceived;   // every frame sent to the card
    int soft_resets = 0;
    int crc_calculations = 0;
};

class mfrc522_sim : public reader_profile {
public:
    mfrc522_sim();
    ~mfrc522_sim();
    mfrc522_sim(const mfrc522_sim&) = delete;
    mfrc522_sim& operator=(const mfrc522_sim&) = delete;

private:
    void on_spi(std::span<uint8_t> bytes);
    uint8_t read(uint8_t address);
    void write(uint8_t address, uint8_t value);
    void run_command(uint8_t command);
    void authenticate();
    void transceive();
    void reset_registers();

    std::vector<uint8_t> fifo_;
    int pending_read_ = -1;
    int power_down_reads_ = 0;
};

}  // namespace fake_idf

#endif
