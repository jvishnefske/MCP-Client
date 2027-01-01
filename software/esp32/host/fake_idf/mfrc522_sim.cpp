// See mfrc522_sim.h.
#include "mfrc522_sim.h"

#include <algorithm>
#include <utility>

#include "fake_idf.h"

namespace fake_idf {

namespace {

// MFRC522 register addresses (datasheet table 20).
constexpr uint8_t kCommandReg = 0x01;
constexpr uint8_t kComIrqReg = 0x04;
constexpr uint8_t kDivIrqReg = 0x05;
constexpr uint8_t kErrorReg = 0x06;
constexpr uint8_t kStatus2Reg = 0x08;
constexpr uint8_t kFIFODataReg = 0x09;
constexpr uint8_t kFIFOLevelReg = 0x0A;
constexpr uint8_t kControlReg = 0x0C;
constexpr uint8_t kBitFramingReg = 0x0D;
constexpr uint8_t kCollReg = 0x0E;
constexpr uint8_t kModeReg = 0x11;
constexpr uint8_t kTxControlReg = 0x14;
constexpr uint8_t kCRCResultRegH = 0x21;
constexpr uint8_t kCRCResultRegL = 0x22;
constexpr uint8_t kVersionReg = 0x37;

// Commands (datasheet table 149).
constexpr uint8_t kIdle = 0x0;
constexpr uint8_t kCalcCRC = 0x3;
constexpr uint8_t kTransceive = 0xC;
constexpr uint8_t kMFAuthent = 0xE;
constexpr uint8_t kSoftReset = 0xF;

// ComIrqReg bits.
constexpr uint8_t kRxIRq = 0x20;
constexpr uint8_t kIdleIRq = 0x10;
constexpr uint8_t kTimerIRq = 0x01;

// ISO 14443-3 / MIFARE.
constexpr uint8_t kCascadeTag = 0x88;
constexpr uint8_t kMifareNak = 0x4;

}  // namespace

std::array<uint8_t, 2> crc_a(const uint8_t* data, size_t length) {
    uint16_t crc = 0x6363;
    for (size_t i = 0; i < length; i++) {
        uint8_t b = data[i] ^ static_cast<uint8_t>(crc & 0xFF);
        b ^= static_cast<uint8_t>(b << 4);
        crc = static_cast<uint16_t>((crc >> 8) ^ (b << 8) ^ (b << 3) ^ (b >> 4));
    }
    return {static_cast<uint8_t>(crc & 0xFF), static_cast<uint8_t>(crc >> 8)};
}

namespace {

std::vector<uint8_t> with_crc(std::vector<uint8_t> data) {
    std::array<uint8_t, 2> crc = crc_a(data.data(), data.size());
    data.push_back(crc[0]);
    data.push_back(crc[1]);
    return data;
}

bool crc_ok(const std::vector<uint8_t>& frame) {
    if (frame.size() < 3) {
        return false;
    }
    std::array<uint8_t, 2> crc = crc_a(frame.data(), frame.size() - 2);
    return frame[frame.size() - 2] == crc[0] && frame[frame.size() - 1] == crc[1];
}

picc_reply no_answer() {
    picc_reply r;
    r.timeout = true;
    return r;
}

picc_reply nak() {
    picc_reply r;
    r.data = {kMifareNak};
    r.last_bits = 4;
    return r;
}

}  // namespace

// ---- card ----

iso14443a_card::iso14443a_card(std::vector<uint8_t> uid_bytes, uint8_t sak_byte, kind card_type)
    : uid(std::move(uid_bytes)), sak(sak_byte), type(card_type) {}

int iso14443a_card::levels() const {
    return uid.size() == 4 ? 1 : (uid.size() == 7 ? 2 : 3);
}

std::array<uint8_t, 5> iso14443a_card::level_bytes(int level) const {
    std::array<uint8_t, 5> out{};
    bool last = level == levels() - 1;
    size_t from = static_cast<size_t>(level) * 3;
    if (last) {
        for (size_t i = 0; i < 4; i++) {
            out[i] = uid[from + i];
        }
    } else {
        out[0] = kCascadeTag;
        for (size_t i = 0; i < 3; i++) {
            out[i + 1] = uid[from + i];
        }
    }
    out[4] = out[0] ^ out[1] ^ out[2] ^ out[3];
    return out;
}

picc_reply iso14443a_card::respond(const std::vector<uint8_t>& frame, uint8_t tx_last_bits) {
    if (frame.empty()) {
        return no_answer();
    }
    uint8_t cmd = frame[0];
    if (frame.size() == 1 && tx_last_bits == 7 && (cmd == 0x26 || cmd == 0x52)) {  // REQA / WUPA
        bool wakes = current == state::idle || (cmd == 0x52 && current == state::halt);
        if (!wakes) {
            return no_answer();
        }
        current = state::ready;
        picc_reply r;
        r.data.assign(atqa.begin(), atqa.end());
        return r;
    }
    if (cmd == 0x93 || cmd == 0x95 || cmd == 0x97) {  // ANTICOLLISION / SELECT, cascade level 1..3
        int level = (cmd - 0x93) / 2;
        if (current != state::ready || level >= levels() || frame.size() < 2) {
            return no_answer();
        }
        std::array<uint8_t, 5> expected = level_bytes(level);
        uint8_t nvb = frame[1];
        if (nvb == 0x70) {  // SELECT
            if (frame.size() != 9 || !crc_ok(frame) || !std::equal(expected.begin(), expected.end(), frame.begin() + 2)) {
                return no_answer();
            }
            bool last = level == levels() - 1;
            if (last) {
                current = state::active;
            }
            picc_reply r;
            r.data = with_crc({static_cast<uint8_t>(last ? sak : 0x04)});
            return r;
        }
        // ANTICOLLISION: answer the UID bits from the first byte that is not complete yet.
        int known_bits = ((nvb >> 4) - 2) * 8 + (nvb & 0x0F);
        picc_reply r;
        r.data.assign(expected.begin() + known_bits / 8, expected.end());
        if (level == 0 && known_bits == 0 && collision_coll_reg != 0 && !collided_) {
            collided_ = true;
            r.error = 0x08;  // CollErr
            r.coll = collision_coll_reg;
        }
        return r;
    }
    if (current != state::active) {
        return no_answer();
    }
    if (cmd == 0x50 && frame.size() == 4 && frame[1] == 0 && crc_ok(frame)) {  // HLTA: no answer
        current = state::halt;
        halts++;
        authenticated_ = false;
        return no_answer();
    }
    if (cmd == 0x30 && frame.size() == 4 && crc_ok(frame)) {  // READ
        uint8_t address = frame[1];
        std::vector<uint8_t> data;
        if (type == kind::mifare_classic) {
            int sector = address < 128 ? address / 4 : 32 + (address - 128) / 16;
            if (!authenticated_ || sector != authenticated_sector_ ||
                std::find(unreadable_blocks.begin(), unreadable_blocks.end(), address) != unreadable_blocks.end()) {
                return nak();
            }
            std::array<uint8_t, 16> block = blocks.count(address) ? blocks[address] : std::array<uint8_t, 16>{};
            data.assign(block.begin(), block.end());
        } else {
            if (address >= ultralight_pages) {
                return nak();
            }
            for (uint8_t i = 0; i < 4; i++) {
                uint8_t page = static_cast<uint8_t>((address + i) % ultralight_pages);
                std::array<uint8_t, 4> content = pages.count(page) ? pages[page] : std::array<uint8_t, 4>{};
                data.insert(data.end(), content.begin(), content.end());
            }
        }
        picc_reply r;
        r.data = with_crc(data);
        return r;
    }
    return nak();
}

bool iso14443a_card::authenticate(uint8_t command, uint8_t block, const uint8_t* key, const uint8_t* uid4) {
    if (type != kind::mifare_classic || current != state::active || command != 0x60) {
        return false;
    }
    if (!std::equal(uid4, uid4 + 4, uid.end() - 4)) {
        return false;
    }
    int sector = block < 128 ? block / 4 : 32 + (block - 128) / 16;
    std::array<uint8_t, 6> expected = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    if (sector_keys.count(static_cast<uint8_t>(sector))) {
        expected = sector_keys[static_cast<uint8_t>(sector)];
    }
    authenticated_ = std::equal(expected.begin(), expected.end(), key);
    authenticated_sector_ = authenticated_ ? sector : -1;
    return authenticated_;
}

// ---- reader chip ----

mfrc522_sim::mfrc522_sim() {
    reset_registers();
    st().spi_device = [this](uint8_t* bytes, size_t length) { on_spi(bytes, length); };
}

mfrc522_sim::~mfrc522_sim() {
    st().spi_device = nullptr;
}

void mfrc522_sim::reset_registers() {
    regs.fill(0);
    regs[kCommandReg] = 0x20;  // RcvOff=1, command Idle
    regs[kModeReg] = 0x3F;
    regs[kTxControlReg] = 0x80;
    fifo_.clear();
}

// SPI (datasheet 8.1.2): the first byte of a frame is an address byte, bit 7 = read, bits 6..1 = address.
// In a read frame every byte is the next address (0 ends) and MISO returns the register addressed by the
// previous byte; in a write frame the bytes after the address are data. The library sends multi-byte reads
// as one-byte transactions, so a pending read address carries over to the next transaction.
void mfrc522_sim::on_spi(uint8_t* bytes, size_t length) {
    if (length == 0) {
        return;
    }
    uint8_t first = bytes[0];
    bool read_frame = (first & 0x80) != 0;
    uint8_t address = (first >> 1) & 0x3F;
    if (read_frame) {
        for (size_t i = 0; i < length; i++) {
            uint8_t tx = bytes[i];
            bytes[i] = pending_read_ >= 0 ? read(static_cast<uint8_t>(pending_read_)) : 0;
            pending_read_ = (tx & 0x80) ? (tx >> 1) & 0x3F : -1;
        }
        return;
    }
    if (pending_read_ >= 0) {
        bytes[0] = read(static_cast<uint8_t>(pending_read_));
    } else {
        bytes[0] = 0;
    }
    pending_read_ = -1;
    for (size_t i = 1; i < length; i++) {
        uint8_t value = bytes[i];
        bytes[i] = 0;
        write(address, value);
    }
}

uint8_t mfrc522_sim::read(uint8_t address) {
    switch (address) {
    case kFIFODataReg: {
        if (fifo_.empty()) {
            return 0;
        }
        uint8_t value = fifo_.front();
        fifo_.erase(fifo_.begin());
        return value;
    }
    case kFIFOLevelReg:
        return static_cast<uint8_t>(fifo_.size());
    case kVersionReg:
        return version;
    case kComIrqReg:
        return irq_dead ? 0 : regs[kComIrqReg];
    case kCommandReg:
        if (power_down_reads_ > 0) {
            power_down_reads_--;
            return static_cast<uint8_t>(regs[kCommandReg] | 0x10);
        }
        return regs[kCommandReg];
    default:
        return regs[address];
    }
}

void mfrc522_sim::write(uint8_t address, uint8_t value) {
    switch (address) {
    case kCommandReg:
        regs[kCommandReg] = static_cast<uint8_t>((regs[kCommandReg] & 0xE0) | (value & 0x1F));
        run_command(value & 0x0F);
        break;
    case kComIrqReg:
    case kDivIrqReg:  // Set1/Set2 (bit 7): 1 sets the marked bits, 0 clears them.
        if (value & 0x80) {
            regs[address] |= value & 0x7F;
        } else {
            regs[address] &= static_cast<uint8_t>(~value);
        }
        break;
    case kFIFOLevelReg:
        if (value & 0x80) {
            fifo_.clear();
        }
        break;
    case kFIFODataReg:
        if (fifo_.size() < 64) {
            fifo_.push_back(value);
        }
        break;
    case kBitFramingReg:
        regs[kBitFramingReg] = static_cast<uint8_t>(value & 0x7F);
        if ((value & 0x80) && (regs[kCommandReg] & 0x0F) == kTransceive) {
            transceive();
        }
        break;
    case kErrorReg:
    case kVersionReg:
        break;  // read-only
    default:
        regs[address] = value;
        break;
    }
}

void mfrc522_sim::run_command(uint8_t command) {
    switch (command) {
    case kSoftReset:
        soft_resets++;
        reset_registers();
        power_down_reads_ = power_down ? 2 : 0;
        break;
    case kCalcCRC: {
        crc_calculations++;
        if (!crc_unit_works) {
            break;
        }
        std::array<uint8_t, 2> crc = crc_a(fifo_.data(), fifo_.size());
        fifo_.clear();
        regs[kCRCResultRegL] = crc[0];
        regs[kCRCResultRegH] = crc[1];
        regs[kDivIrqReg] |= 0x04;  // CRCIRq
        break;
    }
    case kMFAuthent: {
        std::vector<uint8_t> data = fifo_;
        fifo_.clear();
        bool ok = data.size() == 12 && card != nullptr && card->authenticate(data[0], data[1], &data[2], &data[8]);
        if (ok) {
            regs[kStatus2Reg] |= 0x08;  // MFCrypto1On
            regs[kComIrqReg] |= kIdleIRq;
        } else {
            regs[kComIrqReg] |= kTimerIRq;
        }
        break;
    }
    case kIdle:
    case kTransceive:  // starts when StartSend is set
    default:
        break;
    }
}

void mfrc522_sim::transceive() {
    std::vector<uint8_t> frame = fifo_;
    fifo_.clear();
    uint8_t tx_last_bits = regs[kBitFramingReg] & 0x07;
    transceived.push_back(frame);
    picc_reply reply;
    if (script) {
        reply = script(frame, tx_last_bits);
    } else if (card != nullptr) {
        reply = card->respond(frame, tx_last_bits);
    } else {
        reply = no_answer();
    }
    if (reply.timeout) {
        regs[kComIrqReg] |= kTimerIRq;
        return;
    }
    fifo_ = reply.data;
    regs[kControlReg] = static_cast<uint8_t>((regs[kControlReg] & 0xF8) | (reply.last_bits & 0x07));
    regs[kErrorReg] = reply.error;
    regs[kCollReg] = static_cast<uint8_t>((regs[kCollReg] & 0x80) | (reply.coll & 0x7F));
    regs[kComIrqReg] |= kRxIRq | kIdleIRq;
}

}  // namespace fake_idf
