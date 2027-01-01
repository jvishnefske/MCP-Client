// See mfrc522_sim.h.
#include "mfrc522_sim.h"

#include <algorithm>
#include <cstddef>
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

std::array<uint8_t, 2> crc_a(std::span<const uint8_t> data) {
    uint16_t crc = 0x6363;
    for (uint8_t value : data) {
        std::byte b = std::byte{value} ^ std::byte{static_cast<uint8_t>(crc & 0xFF)};
        b ^= b << 4;
        const auto v = std::to_integer<uint16_t>(b);
        crc = static_cast<uint16_t>((crc >> 8) ^ (v << 8) ^ (v << 3) ^ (v >> 4));
    }
    return {static_cast<uint8_t>(crc & 0xFF), static_cast<uint8_t>(crc >> 8)};
}

namespace {

std::vector<uint8_t> with_crc(std::vector<uint8_t> data) {
    std::array<uint8_t, 2> crc = crc_a(data);
    data.push_back(crc[0]);
    data.push_back(crc[1]);
    return data;
}

bool crc_ok(const std::vector<uint8_t>& frame) {
    if (frame.size() < 3) {
        return false;
    }
    std::array<uint8_t, 2> crc = crc_a(std::span(frame).first(frame.size() - 2));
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

picc_reply answer(std::vector<uint8_t> data) {
    picc_reply r;
    r.data = std::move(data);
    return r;
}

// MIFARE Classic: the sector a block is in (32 sectors of 4 blocks, then 8 of 16).
int classic_sector(uint8_t block) {
    return block < 128 ? block / 4 : 32 + (block - 128) / 16;
}

uint8_t bits(uint8_t value, uint8_t mask) {
    return std::to_integer<uint8_t>(std::byte{value} & std::byte{mask});
}

bool any_bits(uint8_t value, uint8_t mask) {
    return bits(value, mask) != 0;
}

std::byte as_byte(uint8_t value) {
    return std::byte{value};
}

}  // namespace

// ---- card ----

iso14443a_card::iso14443a_card(std::vector<uint8_t> uid_bytes, uint8_t sak_byte, kind card_type) {
    uid = std::move(uid_bytes);
    sak = sak_byte;
    type = card_type;
}

int iso14443a_card::levels() const {
    if (uid.size() == 4) {
        return 1;
    }
    return uid.size() == 7 ? 2 : 3;
}

std::array<uint8_t, 5> iso14443a_card::level_bytes(int level) const {
    std::array<uint8_t, 5> out{};
    const auto from = uid.begin() + static_cast<std::ptrdiff_t>(level) * 3;
    if (level == levels() - 1) {
        std::copy(from, from + 4, out.begin());
    } else {
        out[0] = kCascadeTag;
        std::copy(from, from + 3, out.begin() + 1);
    }
    out[4] = std::to_integer<uint8_t>(as_byte(out[0]) ^ as_byte(out[1]) ^ as_byte(out[2]) ^ as_byte(out[3]));
    return out;
}

// REQA (0x26) wakes an idle card, WUPA (0x52) a halted one too.
picc_reply iso14443a_card::request(uint8_t cmd) {
    using enum card_profile::state;
    if (const bool wakes = current == idle || (cmd == 0x52 && current == halt); !wakes) {
        return no_answer();
    }
    current = ready;
    return answer({atqa.begin(), atqa.end()});
}

// ANTICOLLISION / SELECT of cascade level 1..3 (commands 0x93, 0x95, 0x97).
picc_reply iso14443a_card::select_or_anticollision(const std::vector<uint8_t>& frame) {
    const int level = (frame[0] - 0x93) / 2;
    if (current != state::ready || level >= levels() || frame.size() < 2) {
        return no_answer();
    }
    const std::array<uint8_t, 5> expected = level_bytes(level);
    const uint8_t nvb = frame[1];
    if (nvb == 0x70) {  // SELECT
        if (frame.size() != 9 || !crc_ok(frame) || !std::equal(expected.begin(), expected.end(), frame.begin() + 2)) {
            return no_answer();
        }
        const bool last = level == levels() - 1;
        if (last) {
            current = state::active;
        }
        return answer(with_crc({last ? sak : uint8_t{0x04}}));
    }
    // ANTICOLLISION: answer the UID bits from the first byte that is not complete yet.
    const int known_bits = (std::to_integer<int>(as_byte(nvb) >> 4) - 2) * 8 + bits(nvb, 0x0F);
    picc_reply r = answer({expected.begin() + known_bits / 8, expected.end()});
    if (level == 0 && known_bits == 0 && collision_coll_reg != 0 && !collided_) {
        collided_ = true;
        r.error = 0x08;  // CollErr
        r.coll = collision_coll_reg;
    }
    return r;
}

// READ: 16 bytes, from one Classic block or four Ultralight pages.
picc_reply iso14443a_card::read_block(uint8_t address) const {
    std::vector<uint8_t> data;
    if (type == kind::mifare_classic) {
        if (!authenticated_ || classic_sector(address) != authenticated_sector_ ||
            std::ranges::find(unreadable_blocks, address) != unreadable_blocks.end()) {
            return nak();
        }
        const auto block = blocks.find(address);
        const std::array<uint8_t, 16> content = block == blocks.end() ? std::array<uint8_t, 16>{} : block->second;
        data.assign(content.begin(), content.end());
    } else {
        if (address >= ultralight_pages) {
            return nak();
        }
        for (uint8_t i = 0; i < 4; i++) {
            const auto page = pages.find(static_cast<uint8_t>((address + i) % ultralight_pages));
            const std::array<uint8_t, 4> content = page == pages.end() ? std::array<uint8_t, 4>{} : page->second;
            data.insert(data.end(), content.begin(), content.end());
        }
    }
    return answer(with_crc(data));
}

picc_reply iso14443a_card::respond(const std::vector<uint8_t>& frame, uint8_t tx_last_bits) {
    if (frame.empty()) {
        return no_answer();
    }
    const uint8_t cmd = frame[0];
    if (frame.size() == 1 && tx_last_bits == 7 && (cmd == 0x26 || cmd == 0x52)) {
        return request(cmd);
    }
    if (cmd == 0x93 || cmd == 0x95 || cmd == 0x97) {
        return select_or_anticollision(frame);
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
    if (cmd == 0x30 && frame.size() == 4 && crc_ok(frame)) {
        return read_block(frame[1]);
    }
    return nak();
}

bool iso14443a_card::authenticate(uint8_t command, uint8_t block, std::span<const uint8_t> key,
                                  std::span<const uint8_t> uid4) {
    if (type != kind::mifare_classic || current != state::active || command != 0x60) {
        return false;
    }
    if (!std::ranges::equal(uid4, std::span(uid).last(4))) {
        return false;
    }
    const int sector = classic_sector(block);
    std::array<uint8_t, 6> expected = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    if (const auto found = sector_keys.find(static_cast<uint8_t>(sector)); found != sector_keys.end()) {
        expected = found->second;
    }
    authenticated_ = std::ranges::equal(expected, key);
    authenticated_sector_ = authenticated_ ? sector : -1;
    return authenticated_;
}

// ---- reader chip ----

mfrc522_sim::mfrc522_sim() {
    reset_registers();
    st().spi.device = [this](std::span<uint8_t> bytes) { on_spi(bytes); };
}

mfrc522_sim::~mfrc522_sim() {
    st().spi.device = nullptr;
}

void mfrc522_sim::reset_registers() {
    regs.fill(std::byte{0});
    regs[kCommandReg] = std::byte{0x20};  // RcvOff=1, command Idle
    regs[kModeReg] = std::byte{0x3F};
    regs[kTxControlReg] = std::byte{0x80};
    fifo_.clear();
}

// SPI (datasheet 8.1.2): the first byte of a frame is an address byte, bit 7 = read, bits 6..1 = address.
// In a read frame every byte is the next address (0 ends) and MISO returns the register addressed by the
// previous byte; in a write frame the bytes after the address are data. The library sends multi-byte reads
// as one-byte transactions, so a pending read address carries over to the next transaction.
void mfrc522_sim::on_spi(std::span<uint8_t> bytes) {
    if (bytes.empty()) {
        return;
    }
    const uint8_t first = bytes[0];
    const auto address_of = [](uint8_t byte) { return std::to_integer<uint8_t>((as_byte(byte) >> 1) & std::byte{0x3F}); };
    if (any_bits(first, 0x80)) {  // read frame
        for (uint8_t& byte : bytes) {
            const uint8_t tx = byte;
            byte = pending_read_ >= 0 ? read(static_cast<uint8_t>(pending_read_)) : 0;
            pending_read_ = any_bits(tx, 0x80) ? address_of(tx) : -1;
        }
        return;
    }
    bytes[0] = pending_read_ >= 0 ? read(static_cast<uint8_t>(pending_read_)) : 0;
    pending_read_ = -1;
    for (uint8_t& byte : bytes.subspan(1)) {
        const uint8_t value = byte;
        byte = 0;
        write(address_of(first), value);
    }
}

uint8_t mfrc522_sim::read(uint8_t address) {
    switch (address) {
    case kFIFODataReg: {
        if (fifo_.empty()) {
            return 0;
        }
        const uint8_t value = fifo_.front();
        fifo_.erase(fifo_.begin());
        return value;
    }
    case kFIFOLevelReg:
        return static_cast<uint8_t>(fifo_.size());
    case kVersionReg:
        return version;
    case kComIrqReg:
        return irq_dead ? 0 : std::to_integer<uint8_t>(regs[kComIrqReg]);
    case kCommandReg:
        if (power_down_reads_ > 0) {
            power_down_reads_--;
            return std::to_integer<uint8_t>(regs[kCommandReg] | std::byte{0x10});
        }
        return std::to_integer<uint8_t>(regs[kCommandReg]);
    default:
        return std::to_integer<uint8_t>(regs[address]);
    }
}

void mfrc522_sim::write(uint8_t address, uint8_t value) {
    const std::byte v{value};
    switch (address) {
    case kCommandReg:
        regs[kCommandReg] = (regs[kCommandReg] & std::byte{0xE0}) | (v & std::byte{0x1F});
        run_command(bits(value, 0x0F));
        break;
    case kComIrqReg:
    case kDivIrqReg:  // Set1/Set2 (bit 7): 1 sets the marked bits, 0 clears them.
        if (any_bits(value, 0x80)) {
            regs[address] |= v & std::byte{0x7F};
        } else {
            regs[address] &= ~v;
        }
        break;
    case kFIFOLevelReg:
        if (any_bits(value, 0x80)) {
            fifo_.clear();
        }
        break;
    case kFIFODataReg:
        if (fifo_.size() < 64) {
            fifo_.push_back(value);
        }
        break;
    case kBitFramingReg:
        regs[kBitFramingReg] = v & std::byte{0x7F};
        if (any_bits(value, 0x80) && (regs[kCommandReg] & std::byte{0x0F}) == std::byte{kTransceive}) {
            transceive();
        }
        break;
    case kErrorReg:
    case kVersionReg:
        break;  // read-only
    default:
        regs[address] = v;
        break;
    }
}

void mfrc522_sim::authenticate() {
    const std::vector<uint8_t> data = fifo_;
    fifo_.clear();
    if (data.size() == 12 && card != nullptr &&
        card->authenticate(data[0], data[1], std::span(data).subspan(2, 6), std::span(data).subspan(8, 4))) {
        regs[kStatus2Reg] |= std::byte{0x08};  // MFCrypto1On
        regs[kComIrqReg] |= std::byte{kIdleIRq};
    } else {
        regs[kComIrqReg] |= std::byte{kTimerIRq};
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
        const std::array<uint8_t, 2> crc = crc_a(fifo_);
        fifo_.clear();
        regs[kCRCResultRegL] = std::byte{crc[0]};
        regs[kCRCResultRegH] = std::byte{crc[1]};
        regs[kDivIrqReg] |= std::byte{0x04};  // CRCIRq
        break;
    }
    case kMFAuthent:
        authenticate();
        break;
    case kIdle:
    case kTransceive:  // starts when StartSend is set
    default:
        break;
    }
}

void mfrc522_sim::transceive() {
    std::vector<uint8_t> frame = fifo_;
    fifo_.clear();
    const uint8_t tx_last_bits = std::to_integer<uint8_t>(regs[kBitFramingReg] & std::byte{0x07});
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
        regs[kComIrqReg] |= std::byte{kTimerIRq};
        return;
    }
    fifo_ = reply.data;
    regs[kControlReg] = (regs[kControlReg] & std::byte{0xF8}) | (as_byte(reply.last_bits) & std::byte{0x07});
    regs[kErrorReg] = std::byte{reply.error};
    regs[kCollReg] = (regs[kCollReg] & std::byte{0x80}) | (as_byte(reply.coll) & std::byte{0x7F});
    regs[kComIrqReg] |= std::byte{kRxIRq} | std::byte{kIdleIRq};
}

}  // namespace fake_idf
