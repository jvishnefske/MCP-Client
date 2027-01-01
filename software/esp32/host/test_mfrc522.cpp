// Host tests of lib/cpp_tools/MFRC522 and lib/mcp_client/reader against the simulated reader chip
// and cards in fake_idf/mfrc522_sim.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "MFRC522.h"
#include "check.h"
#include "fake_idf.h"
#include "mfrc522_sim.h"
#include "reader.h"

using fake_idf::iso14443a_card;
using fake_idf::mfrc522_sim;
using fake_idf::picc_reply;

namespace {

constexpr uint8_t kNoPin = MFRC522::UNUSED_PIN;

// MFRC522 register addresses from the datasheet, to read the simulated chip's registers.
constexpr size_t kStatus2Reg = 0x08;
constexpr size_t kTxControlReg = 0x14;
constexpr size_t kTxASKReg = 0x15;
constexpr size_t kModeReg = 0x11;
constexpr size_t kTModeReg = 0x2A;
constexpr size_t kTPrescalerReg = 0x2B;
constexpr size_t kTReloadRegH = 0x2C;
constexpr size_t kTReloadRegL = 0x2D;

iso14443a_card ClassicCard(std::vector<uint8_t> uid, uint8_t sak = 0x08) {
  return iso14443a_card(std::move(uid), sak, iso14443a_card::kind::mifare_classic);
}

picc_reply Reply(std::vector<uint8_t> data, uint8_t last_bits = 0) {
  picc_reply r;
  r.data = std::move(data);
  r.last_bits = last_bits;
  return r;
}

picc_reply WithCrc(std::vector<uint8_t> data) {
  std::array<uint8_t, 2> crc = fake_idf::crc_a(data);
  data.push_back(crc[0]);
  data.push_back(crc[1]);
  return Reply(std::move(data));
}

std::array<uint8_t, 16> SectorTrailer(uint8_t b6, uint8_t b7, uint8_t b8) {
  return {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, b6, b7, b8, 0x69, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
}

// A MIFARE value block holding value at block address addr.
std::array<uint8_t, 16> ValueBlock(uint32_t value, uint8_t addr) {
  std::array<uint8_t, 16> b{};
  const auto inverted = [](std::byte byte) { return std::to_integer<uint8_t>(~byte); };
  for (size_t i = 0; i < 4; i++) {
    const std::byte byte{static_cast<uint8_t>(value >> (8 * i))};
    b[i] = std::to_integer<uint8_t>(byte);
    b[4 + i] = inverted(byte);
    b[8 + i] = std::to_integer<uint8_t>(byte);
  }
  b[12] = addr;
  b[13] = inverted(std::byte{addr});
  b[14] = addr;
  b[15] = inverted(std::byte{addr});
  return b;
}

// A register of the simulated chip, as a number.
uint8_t Reg(const mfrc522_sim& chip, size_t address) {
  return std::to_integer<uint8_t>(chip.regs[address]);
}

bool RegBits(const mfrc522_sim& chip, size_t address, uint8_t mask) {
  return (chip.regs[address] & std::byte{mask}) == std::byte{mask};
}

void TestCrcCoprocessor(Checker& t) {
  fake_idf::reset();
  mfrc522_sim chip;
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  // ISO/IEC 14443-3 Annex B examples.
  std::array<uint8_t, 2> zeros = {0x00, 0x00};
  std::array<uint8_t, 2> result{};
  t.check(reader.PCD_CalculateCRC(zeros.data(), 2, result.data()) == MFRC522::STATUS_OK);
  t.check(result[0] == 0xA0 && result[1] == 0x1E);
  std::array<uint8_t, 2> data = {0x12, 0x34};
  t.check(reader.PCD_CalculateCRC(data.data(), 2, result.data()) == MFRC522::STATUS_OK);
  t.check(result[0] == 0x26 && result[1] == 0xCF);
  // A coprocessor that never finishes times out instead of hanging.
  chip.crc_unit_works = false;
  t.check(reader.PCD_CalculateCRC(data.data(), 2, result.data()) == MFRC522::STATUS_TIMEOUT);
}

void TestInit(Checker& t) {
  fake_idf::reset();
  mfrc522_sim chip;
  MFRC522 reader{};
  chip.power_down = true;  // the PowerDown bit reads set for a while after the soft reset
  reader.PCD_Init(5, kNoPin);
  t.check(chip.soft_resets == 1);
  t.check(Reg(chip, kTModeReg) == 0x80 && Reg(chip, kTPrescalerReg) == 0xA9);
  t.check(Reg(chip, kTReloadRegH) == 0x03 && Reg(chip, kTReloadRegL) == 0xE8);  // 25 ms timeout
  t.check(Reg(chip, kTxASKReg) == 0x40 && Reg(chip, kModeReg) == 0x3D);
  t.check(RegBits(chip, kTxControlReg, 0x03));  // antenna on
  t.check(fake_idf::st().spi.devices == 1);

  // A reset pin held low (power down): the library releases it for a hard reset instead.
  fake_idf::reset();
  mfrc522_sim chip2;
  MFRC522 reader2{};
  reader2.PCD_Init(5, 4);
  t.check(chip2.soft_resets == 0);
  t.check(fake_idf::st().gpio.level[4] == 1);
  t.check(fake_idf::st().gpio.direction[4] == GPIO_MODE_OUTPUT);
  t.check(fake_idf::st().clock.delayed_ticks == 5);  // 50 ms oscillator start-up

  // Reset pin already high: soft reset.
  fake_idf::reset();
  mfrc522_sim chip3;
  MFRC522 reader3{};
  fake_idf::st().gpio.level[4] = 1;
  reader3.PCD_Init(5, 4);
  t.check(chip3.soft_resets == 1);
}

void TestVersionDump(Checker& t) {
  const std::array<std::pair<uint8_t, const char*>, 5> versions = {{
      {0x92, "Firmware Version: 0x92 = v2.0"},
      {0x91, "Firmware Version: 0x91 = v1.0"},
      {0x90, "Firmware Version: 0x90 = v0.0"},
      {0x88, "Firmware Version: 0x88 = (clone)"},
      {0x12, "Firmware Version: 0x12 = (unknown)"},
  }};
  for (const auto& [version, text] : versions) {
    fake_idf::reset();
    mfrc522_sim chip;
    chip.version = version;
    MFRC522 reader{};
    reader.PCD_Init(5, kNoPin);
    reader.PCD_DumpVersionToSerial();
    t.check(fake_idf::logged(text));
    t.check(!fake_idf::logged("Communication failure"));
  }
  for (uint8_t version : {uint8_t{0x00}, uint8_t{0xFF}}) {
    fake_idf::reset();
    mfrc522_sim chip;
    chip.version = version;
    MFRC522 reader{};
    reader.PCD_Init(5, kNoPin);
    reader.PCD_DumpVersionToSerial();
    t.check(fake_idf::logged("WARNING: Communication failure, is the MFRC522 properly connected?"));
  }
}

void TestSelectSingleSizeUid(Checker& t) {
  fake_idf::reset();
  mfrc522_sim chip;
  iso14443a_card card = ClassicCard({0x0A, 0x1B, 0x2C, 0x3D});
  chip.card = &card;
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  t.check(!reader.PICC_ReadCardSerial());  // no REQA yet: an idle card ignores ANTICOLLISION
  t.check(reader.PICC_IsNewCardPresent());
  t.check(reader.PICC_ReadCardSerial());
  t.check(reader.uid.size == 4);
  t.check(std::equal(card.uid.begin(), card.uid.end(), reader.uid.uidByte));
  t.check(reader.uid.sak == 0x08);
  t.check(MFRC522::PICC_GetType(reader.uid.sak) == MFRC522::PICC_TYPE_MIFARE_1K);
  t.check(card.current == iso14443a_card::state::active);
  // The REQA frame is 7 bits; ANTICOLLISION has NVB 0x20, SELECT 0x70 with BCC and CRC_A.
  const auto& frames = chip.transceived;
  auto anticollision =
      std::ranges::find_if(frames, [](const std::vector<uint8_t>& f) { return f.size() == 2 && f[0] == 0x93; });
  t.check(anticollision != frames.end() && (*anticollision)[1] == 0x20);
  const std::vector<uint8_t>& select = frames.back();
  t.check(select.size() == 9 && select[1] == 0x70 && select[6] == (0x0A ^ 0x1B ^ 0x2C ^ 0x3D));
  // An active card does not answer REQA: no new card.
  t.check(!reader.PICC_IsNewCardPresent());
}

void TestSelectCascadedUids(Checker& t) {
  struct Case {
    std::vector<uint8_t> uid;
    uint8_t sak;
  };
  const std::array<Case, 2> cases = {{
      {{0x04, 0x91, 0x22, 0x33, 0x44, 0x55, 0x66}, 0x00},                    // double size (Ultralight)
      {{0x04, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09}, 0x20},  // triple size (ISO 14443-4)
  }};
  for (const Case& c : cases) {
    fake_idf::reset();
    mfrc522_sim chip;
    iso14443a_card card(c.uid, c.sak, iso14443a_card::kind::mifare_ultralight);
    chip.card = &card;
    MFRC522 reader{};
    reader.PCD_Init(5, kNoPin);
    t.check(reader.PICC_IsNewCardPresent());
    t.check(reader.PICC_ReadCardSerial());
    t.check(reader.uid.size == c.uid.size());
    t.check(std::equal(c.uid.begin(), c.uid.end(), reader.uid.uidByte));
    t.check(reader.uid.sak == c.sak);
    // One SELECT per cascade level, CL1 then CL2 (then CL3), each preceded by the Cascade Tag where the UID goes on.
    auto selects = std::ranges::count_if(chip.transceived,
                                         [](const std::vector<uint8_t>& f) { return f.size() == 9 && f[1] == 0x70; });
    t.check(selects == (c.uid.size() == 7 ? 2 : 3));
    t.check(chip.transceived[2][0] == 0x93 && chip.transceived[2][2] == 0x88);
  }
  t.check(MFRC522::PICC_GetType(0x00) == MFRC522::PICC_TYPE_MIFARE_UL);
  t.check(MFRC522::PICC_GetType(0x20) == MFRC522::PICC_TYPE_ISO_14443_4);
}

void TestSelectKnownUid(Checker& t) {
  // With all 56 bits of a 7-byte UID supplied, SELECT goes out without ANTICOLLISION.
  fake_idf::reset();
  mfrc522_sim chip;
  iso14443a_card card({0x04, 0x91, 0x22, 0x33, 0x44, 0x55, 0x66}, 0x00, iso14443a_card::kind::mifare_ultralight);
  chip.card = &card;
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  std::array<uint8_t, 2> atqa{};
  uint8_t atqa_size = 2;
  t.check(reader.PICC_RequestA(atqa.data(), &atqa_size) == MFRC522::STATUS_OK);
  t.check(atqa_size == 2 && atqa[0] == 0x04 && atqa[1] == 0x00);
  MFRC522::Uid known{};
  known.size = 7;
  std::ranges::copy(card.uid, known.uidByte);
  size_t before = chip.transceived.size();
  t.check(reader.PICC_Select(&known, 56) == MFRC522::STATUS_OK);
  t.check(chip.transceived.size() - before == 2);  // SELECT CL1 and SELECT CL2 only
  t.check(known.sak == 0x00);
  t.check(reader.PICC_Select(&known, 81) == MFRC522::STATUS_INVALID);
}

void TestSelectCollision(Checker& t) {
  // Two cards answer; the collision is at bit 5 of the first UID byte. The library picks the card
  // with that bit set (ours: 0x1B has bit 4 set) and finishes the ANTICOLLISION from there.
  fake_idf::reset();
  mfrc522_sim chip;
  iso14443a_card card = ClassicCard({0x1B, 0x22, 0x33, 0x44});
  card.collision_coll_reg = 0x05;
  chip.card = &card;
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  t.check(reader.PICC_IsNewCardPresent());
  t.check(reader.PICC_ReadCardSerial());
  t.check(std::equal(card.uid.begin(), card.uid.end(), reader.uid.uidByte));
  bool partial_anticollision = std::ranges::any_of(
      chip.transceived, [](const std::vector<uint8_t>& f) { return f.size() == 3 && f[1] == 0x25; });
  t.check(partial_anticollision);

  // Collision at "position 0" means bit 32: every bit of the level is then known.
  fake_idf::reset();
  mfrc522_sim chip2;
  iso14443a_card card2 = ClassicCard({0x1B, 0x22, 0x33, 0xC4});
  chip2.card = &card2;
  int anticollisions = 0;
  chip2.script = [&anticollisions, &card2](const std::vector<uint8_t>& frame, uint8_t bits) {
    const bool first_anticollision = frame.size() == 2 && frame[0] == 0x93 && anticollisions == 0;
    if (frame.size() == 2 && frame[0] == 0x93) {
      anticollisions++;
    }
    if (first_anticollision) {
      picc_reply r = card2.respond(frame, bits);
      r.error = 0x08;
      r.coll = 0x00;
      return r;
    }
    return card2.respond(frame, bits);
  };
  MFRC522 reader2{};
  reader2.PCD_Init(5, kNoPin);
  t.check(reader2.PICC_IsNewCardPresent());
  t.check(reader2.PICC_ReadCardSerial());
  t.check(reader2.uid.uidByte[3] == 0xC4);

  // CollPosNotValid: nothing to resolve with.
  fake_idf::reset();
  mfrc522_sim chip3;
  chip3.script = [](const std::vector<uint8_t>&, uint8_t) {
    picc_reply r = Reply({0x11, 0x22, 0x33, 0x44, 0x00});
    r.error = 0x08;
    r.coll = 0x20;
    return r;
  };
  MFRC522 reader3{};
  reader3.PCD_Init(5, kNoPin);
  MFRC522::Uid uid{};
  t.check(reader3.PICC_Select(&uid) == MFRC522::STATUS_COLLISION);

  // A second collision at or before the bit already resolved would loop forever: internal error.
  fake_idf::reset();
  mfrc522_sim chip4;
  int round = 0;
  chip4.script = [&round](const std::vector<uint8_t>&, uint8_t) {
    picc_reply r = Reply({0x11, 0x22, 0x33, 0x44, 0x00});
    r.error = 0x08;
    r.coll = round++ == 0 ? 0x05 : 0x03;
    return r;
  };
  MFRC522 reader4{};
  reader4.PCD_Init(5, kNoPin);
  t.check(reader4.PICC_Select(&uid) == MFRC522::STATUS_INTERNAL_ERROR);
}

void TestSelectErrors(Checker& t) {
  MFRC522::Uid uid{};
  // SAK must be 3 bytes (SAK + CRC_A).
  fake_idf::reset();
  mfrc522_sim chip;
  chip.script = [](const std::vector<uint8_t>& frame, uint8_t) {
    if (frame[1] == 0x20) {
      return Reply({0x11, 0x22, 0x33, 0x44, 0x11 ^ 0x22 ^ 0x33 ^ 0x44});
    }
    return Reply({0x08, 0x00});
  };
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  t.check(reader.PICC_Select(&uid) == MFRC522::STATUS_ERROR);

  // SAK with a wrong CRC_A.
  chip.script = [](const std::vector<uint8_t>& frame, uint8_t) {
    if (frame[1] == 0x20) {
      return Reply({0x11, 0x22, 0x33, 0x44, 0x11 ^ 0x22 ^ 0x33 ^ 0x44});
    }
    return Reply({0x08, 0x12, 0x34});
  };
  t.check(reader.PICC_Select(&uid) == MFRC522::STATUS_CRC_WRONG);

  // A card that claims "UID not complete" on every level runs out of cascade levels.
  chip.script = [](const std::vector<uint8_t>& frame, uint8_t) {
    if (frame[1] == 0x20) {
      return Reply({0x88, 0x22, 0x33, 0x44, 0x88 ^ 0x22 ^ 0x33 ^ 0x44});
    }
    return WithCrc({0x04});
  };
  t.check(reader.PICC_Select(&uid) == MFRC522::STATUS_INTERNAL_ERROR);

  // No card: the ANTICOLLISION times out.
  chip.script = nullptr;
  t.check(reader.PICC_Select(&uid) == MFRC522::STATUS_TIMEOUT);

  // The CRC coprocessor fails while building SELECT, or while checking the SAK.
  chip.script = [](const std::vector<uint8_t>&, uint8_t) {
    return Reply({0x11, 0x22, 0x33, 0x44, 0x11 ^ 0x22 ^ 0x33 ^ 0x44});
  };
  chip.crc_unit_works = false;
  t.check(reader.PICC_Select(&uid) == MFRC522::STATUS_TIMEOUT);
  int calculations = 0;
  chip.crc_unit_works = true;
  chip.script = [&chip, &calculations](const std::vector<uint8_t>& frame, uint8_t) {
    if (frame[1] == 0x20) {
      return Reply({0x11, 0x22, 0x33, 0x44, 0x11 ^ 0x22 ^ 0x33 ^ 0x44});
    }
    chip.crc_unit_works = false;
    calculations++;
    return WithCrc({0x08});
  };
  t.check(reader.PICC_Select(&uid) == MFRC522::STATUS_TIMEOUT);
  t.check(calculations == 1);
}

void TestRequestAndWakeup(Checker& t) {
  fake_idf::reset();
  mfrc522_sim chip;
  iso14443a_card card = ClassicCard({0x0A, 0x1B, 0x2C, 0x3D});
  chip.card = &card;
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  std::array<uint8_t, 2> atqa{};
  uint8_t size = 1;
  t.check(reader.PICC_RequestA(atqa.data(), &size) == MFRC522::STATUS_NO_ROOM);
  t.check(reader.PICC_RequestA(nullptr, &size) == MFRC522::STATUS_NO_ROOM);
  size = 2;
  t.check(reader.PICC_IsNewCardPresent());
  t.check(reader.PICC_ReadCardSerial());
  t.check(reader.PICC_HaltA() == MFRC522::STATUS_OK);  // HLTA is acknowledged by silence
  t.check(card.current == iso14443a_card::state::halt && card.halts == 1);
  t.check(!reader.PICC_IsNewCardPresent());  // REQA ignores halted cards
  t.check(reader.PICC_WakeupA(atqa.data(), &size) == MFRC522::STATUS_OK);  // WUPA wakes them
  t.check(card.current == iso14443a_card::state::ready);

  // An ATQA that is not exactly 16 bits.
  chip.script = [](const std::vector<uint8_t>&, uint8_t) { return Reply({0x04}); };
  size = 2;
  t.check(reader.PICC_RequestA(atqa.data(), &size) == MFRC522::STATUS_ERROR);
  chip.script = [](const std::vector<uint8_t>&, uint8_t) { return Reply({0x04, 0x00}, 4); };
  size = 2;
  t.check(reader.PICC_RequestA(atqa.data(), &size) == MFRC522::STATUS_ERROR);
  // Two cards answering REQA at once still count as "a new card".
  chip.script = [](const std::vector<uint8_t>&, uint8_t) {
    picc_reply r = Reply({0x04, 0x00});
    r.error = 0x08;
    return r;
  };
  t.check(reader.PICC_IsNewCardPresent());
}

void TestHaltErrors(Checker& t) {
  fake_idf::reset();
  mfrc522_sim chip;
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  chip.script = [](const std::vector<uint8_t>&, uint8_t) { return Reply({0x00}); };
  t.check(reader.PICC_HaltA() == MFRC522::STATUS_ERROR);  // any answer to HLTA is a NAK
  chip.script = [](const std::vector<uint8_t>&, uint8_t) {
    picc_reply r = Reply({0x00});
    r.error = 0x01;  // ProtocolErr
    return r;
  };
  t.check(reader.PICC_HaltA() == MFRC522::STATUS_ERROR);
  chip.crc_unit_works = false;
  t.check(reader.PICC_HaltA() == MFRC522::STATUS_TIMEOUT);
}

void TestCommunicateWithPicc(Checker& t) {
  fake_idf::reset();
  mfrc522_sim chip;
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  std::array<uint8_t, 18> back{};
  uint8_t back_len = 18;
  std::array<uint8_t, 2> send = {0x30, 0x04};

  // Buffer overflow, parity or protocol errors stop the exchange.
  for (uint8_t error : {uint8_t{0x10}, uint8_t{0x02}, uint8_t{0x01}}) {
    chip.script = [error](const std::vector<uint8_t>&, uint8_t) {
      picc_reply r = Reply({0x01, 0x02});
      r.error = error;
      return r;
    };
    back_len = 18;
    t.check(reader.PCD_TransceiveData(send.data(), 2, back.data(), &back_len) == MFRC522::STATUS_ERROR);
  }
  // More bytes than the caller has room for.
  chip.script = [](const std::vector<uint8_t>&, uint8_t) { return Reply({1, 2, 3, 4, 5}); };
  back_len = 4;
  t.check(reader.PCD_TransceiveData(send.data(), 2, back.data(), &back_len) == MFRC522::STATUS_NO_ROOM);
  // Data received, with the number of valid bits in the last byte passed back.
  chip.script = [](const std::vector<uint8_t>&, uint8_t) { return Reply({0xA5, 0x0B}, 4); };
  back_len = 18;
  uint8_t valid_bits = 0;
  t.check(reader.PCD_TransceiveData(send.data(), 2, back.data(), &back_len, &valid_bits) == MFRC522::STATUS_OK);
  t.check(back_len == 2 && back[0] == 0xA5 && back[1] == 0x0B && valid_bits == 4);
  // Nothing expected back.
  t.check(reader.PCD_TransceiveData(send.data(), 2, nullptr, nullptr) == MFRC522::STATUS_OK);
  // A collision is reported after the data is read.
  chip.script = [](const std::vector<uint8_t>&, uint8_t) {
    picc_reply r = Reply({0x01});
    r.error = 0x08;
    return r;
  };
  back_len = 18;
  t.check(reader.PCD_TransceiveData(send.data(), 2, back.data(), &back_len) == MFRC522::STATUS_COLLISION);
  t.check(back_len == 1);
  // No interrupt at all: the wait loop gives up.
  chip.irq_dead = true;
  t.check(reader.PCD_TransceiveData(send.data(), 2, back.data(), &back_len) == MFRC522::STATUS_TIMEOUT);
  chip.irq_dead = false;

  // CRC_A checking of the response.
  struct CrcCase {
    picc_reply reply;
    MFRC522::StatusCode expected;
  };
  const std::array<CrcCase, 5> crc_cases = {{
      {WithCrc({1, 2, 3, 4}), MFRC522::STATUS_OK},
      {Reply({0x04}, 4), MFRC522::STATUS_MIFARE_NACK},       // MIFARE NAK
      {Reply({0x04}), MFRC522::STATUS_CRC_WRONG},            // one byte: no room for a CRC
      {Reply({1, 2, 3, 0x12, 0x34}, 3), MFRC522::STATUS_CRC_WRONG},  // last byte not complete
      {Reply({1, 2, 3, 0x12, 0x34}), MFRC522::STATUS_CRC_WRONG},
  }};
  for (const CrcCase& c : crc_cases) {
    chip.script = [&c](const std::vector<uint8_t>&, uint8_t) { return c.reply; };
    back_len = 18;
    t.check(reader.PCD_TransceiveData(send.data(), 2, back.data(), &back_len, nullptr, 0, true) == c.expected);
  }
  // The coprocessor fails while checking.
  chip.script = [&chip](const std::vector<uint8_t>&, uint8_t) {
    chip.crc_unit_works = false;
    return WithCrc({1, 2, 3, 4});
  };
  back_len = 18;
  t.check(reader.PCD_TransceiveData(send.data(), 2, back.data(), &back_len, nullptr, 0, true) == MFRC522::STATUS_TIMEOUT);
}

void TestAuthenticateAndRead(Checker& t) {
  fake_idf::reset();
  mfrc522_sim chip;
  iso14443a_card card = ClassicCard({0x0A, 0x1B, 0x2C, 0x3D});
  card.blocks[5] = {0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F};
  chip.card = &card;
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  t.check(reader.PICC_IsNewCardPresent() && reader.PICC_ReadCardSerial());
  std::array<uint8_t, 18> buffer{};
  uint8_t size = 16;
  t.check(reader.MIFARE_Read(5, buffer.data(), &size) == MFRC522::STATUS_NO_ROOM);
  size = 18;
  t.check(reader.MIFARE_Read(5, buffer.data(), &size) == MFRC522::STATUS_MIFARE_NACK);  // not authenticated
  MFRC522::MIFARE_Key key{};
  std::ranges::fill(key.keyByte, 0xFF);
  t.check(reader.PCD_Authenticate(MFRC522::PICC_CMD_MF_AUTH_KEY_A, 4, &key, &reader.uid) == MFRC522::STATUS_OK);
  t.check(RegBits(chip, kStatus2Reg, 0x08));
  size = 18;
  t.check(reader.MIFARE_Read(5, buffer.data(), &size) == MFRC522::STATUS_OK);
  t.check(size == 18 && std::equal(card.blocks[5].begin(), card.blocks[5].end(), buffer.begin()));
  reader.PCD_StopCrypto1();
  t.check(!RegBits(chip, kStatus2Reg, 0x08));
  key.keyByte[0] = 0x00;
  t.check(reader.PCD_Authenticate(MFRC522::PICC_CMD_MF_AUTH_KEY_A, 4, &key, &reader.uid) == MFRC522::STATUS_TIMEOUT);
  chip.crc_unit_works = false;
  size = 18;
  t.check(reader.MIFARE_Read(5, buffer.data(), &size) == MFRC522::STATUS_TIMEOUT);
}

void TestDumpClassic1K(Checker& t) {
  fake_idf::reset();
  mfrc522_sim chip;
  iso14443a_card card = ClassicCard({0x0A, 0x1B, 0x2C, 0x3D});
  for (uint8_t sector = 0; sector < 16; sector++) {
    card.blocks[static_cast<uint8_t>(sector * 4 + 3)] = SectorTrailer(0xFF, 0x07, 0x80);  // transport configuration
  }
  // Sector 1: block 5 is a value block ([C1 C2 C3] = [1 1 0]).
  card.blocks[7] = SectorTrailer(0xDD, 0x27, 0x82);
  card.blocks[5] = ValueBlock(0x12345678, 5);
  // Sector 2: inverted access bits that do not match.
  card.blocks[11] = SectorTrailer(0xFE, 0x07, 0x80);
  // Sector 3 has another key; block 0x35 cannot be read.
  card.sector_keys[3] = {1, 2, 3, 4, 5, 6};
  card.unreadable_blocks = {0x35};
  card.blocks[1] = {0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F, 0x50};
  chip.card = &card;
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  t.check(reader.PICC_IsNewCardPresent() && reader.PICC_ReadCardSerial());
  fake_idf::st().logs.clear();
  reader.PICC_DumpToSerial(&reader.uid);

  t.check(fake_idf::logged("Card UID: 0a1b2c3d"));
  t.check(fake_idf::logged("Card SAK: 08"));
  t.check(fake_idf::logged("PICC type: MIFARE 1KB"));
  t.check(fake_idf::logged("Sector Block   0  1  2  3   4  5  6  7   8  9 10 11  12 13 14 15  AccessBits"));
  // Sector 15's trailer (block 63) is the first line; sector 0's block 0 the last.
  t.check(fake_idf::logged("  15     63   ff ff ff ff  ff ff ff 07  80 69 ff ff  ff ff ff ff  [ 0 0 1 ] "));
  t.check(fake_idf::logged("          1   41 42 43 44  45 46 47 48  49 4a 4b 4c  4d 4e 4f 50  [ 0 0 0 ] "));
  t.check(fake_idf::logged("   0      3   ff ff ff ff"));
  t.check(fake_idf::logged("         62   00 00 00 00"));
  // Value block: the value and its address byte are decoded.
  t.check(fake_idf::logged("          5   78 56 34 12  87 a9 cb ed  78 56 34 12  05 fa 05 fa  [ 1 1 0 ]  Value=0x12345678 Adr=0x5"));
  t.check(fake_idf::logged("Inverted access bits did not match!"));
  t.check(fake_idf::logged("   3     15  PCD_Authenticate() failed: Timeout in communication."));
  t.check(fake_idf::count_logged("PCD_Authenticate() failed") == 1);
  t.check(card.halts == 1);  // halted before Crypto1 is stopped
  t.check(!RegBits(chip, kStatus2Reg, 0x08));  // Crypto1 stopped afterwards

  // A sector whose trailer authenticates but one data block NAKs: the other blocks still dump.
  fake_idf::st().logs.clear();
  card.current = iso14443a_card::state::active;
  card.sector_keys.clear();
  MFRC522::MIFARE_Key key{};
  std::ranges::fill(key.keyByte, 0xFF);
  reader.PICC_DumpMifareClassicSectorToSerial(&reader.uid, &key, 13);
  t.check(fake_idf::logged("         53  MIFARE_Read() failed: A MIFARE PICC responded with NAK."));
  t.check(fake_idf::logged("         52   00 00 00 00"));
  // Sectors past 39 do not exist.
  fake_idf::st().logs.clear();
  reader.PICC_DumpMifareClassicSectorToSerial(&reader.uid, &key, 40);
  t.check(fake_idf::st().logs.empty());
}

void TestDumpClassic4KAndMini(Checker& t) {
  fake_idf::reset();
  mfrc522_sim chip;
  iso14443a_card card = ClassicCard({0x0A, 0x1B, 0x2C, 0x3D}, 0x18);
  // Sector 32 (blocks 128-143): blocks 133-137 (group 1) are value blocks.
  card.blocks[143] = SectorTrailer(0xDD, 0x27, 0x82);
  card.blocks[135] = ValueBlock(0xCAFE, 135);
  card.blocks[3] = SectorTrailer(0xFF, 0x07, 0x80);
  chip.card = &card;
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  t.check(reader.PICC_IsNewCardPresent() && reader.PICC_ReadCardSerial());
  fake_idf::st().logs.clear();
  reader.PICC_DumpToSerial(&reader.uid);
  t.check(fake_idf::logged("PICC type: MIFARE 4KB"));
  t.check(fake_idf::logged("  39    255   00 00 00 00"));
  t.check(fake_idf::logged("  32    143   ff ff ff ff  ff ff dd 27  82 69 ff ff  ff ff ff ff  [ 0 0 1 ] "));
  // The first block of each access group carries the group's bits; value blocks are decoded.
  t.check(fake_idf::logged("        142   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00  [ 0 0 0 ] "));
  t.check(fake_idf::logged("        137   00 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00  [ 1 1 0 ]  Value=0x0 Adr=0x0"));
  t.check(fake_idf::logged("        135   fe ca 00 00  01 35 ff ff  fe ca 00 00  87 78 87 78  Value=0xcafe Adr=0x87"));
  t.check(fake_idf::logged("        128   00 00 00 00"));
  t.check(fake_idf::logged("   0      3   ff ff ff ff"));

  fake_idf::reset();
  mfrc522_sim chip2;
  iso14443a_card mini = ClassicCard({0x0A, 0x1B, 0x2C, 0x3D}, 0x09);
  chip2.card = &mini;
  MFRC522 reader2{};
  reader2.PCD_Init(5, kNoPin);
  t.check(reader2.PICC_IsNewCardPresent() && reader2.PICC_ReadCardSerial());
  fake_idf::st().logs.clear();
  reader2.PICC_DumpToSerial(&reader2.uid);
  t.check(fake_idf::logged("PICC type: MIFARE Mini, 320 bytes"));
  t.check(fake_idf::logged("   4     19   00 00 00 00"));
  t.check(!fake_idf::logged("   5     23"));
}

void TestDumpUltralight(Checker& t) {
  fake_idf::reset();
  mfrc522_sim chip;
  iso14443a_card card({0x04, 0x91, 0x22, 0x33, 0x44, 0x55, 0x66}, 0x00, iso14443a_card::kind::mifare_ultralight);
  card.pages[0] = {0x04, 0x91, 0x22, 0x27};
  card.pages[4] = {0xDE, 0xAD, 0xBE, 0xEF};
  card.ultralight_pages = 12;  // the read of pages 12-15 is NAKed
  chip.card = &card;
  MFRC522 reader{};
  reader.PCD_Init(5, kNoPin);
  t.check(reader.PICC_IsNewCardPresent() && reader.PICC_ReadCardSerial());
  fake_idf::st().logs.clear();
  reader.PICC_DumpToSerial(&reader.uid);
  t.check(fake_idf::logged("PICC type: MIFARE Ultralight or Ultralight C"));
  // The library pads these hex bytes with spaces, not zeros.
  t.check(fake_idf::logged("Page  0  1  2  3  0  4912227"));
  t.check(fake_idf::logged("  4 deadbeef"));
  t.check(fake_idf::logged("MIFARE_Read() failed: A MIFARE PICC responded with NAK."));
  t.check(card.halts == 1);

  // Types without a memory dump.
  for (uint8_t sak : {uint8_t{0x20}, uint8_t{0x04}, uint8_t{0x7F}}) {
    fake_idf::st().logs.clear();
    MFRC522::Uid uid{};
    uid.size = 4;
    uid.sak = sak;
    reader.PICC_DumpToSerial(&uid);
    t.check(fake_idf::logged("Dumping memory contents not implemented for that PICC type.") == (sak == 0x20));
  }
}

void TestReader(Checker& t) {
  fake_idf::reset();
  mfrc522_sim chip;
  Reader reader{};
  t.check(reader.init());
  t.check(fake_idf::logged("Firmware Version: 0x92 = v2.0"));
  std::array<uint8_t, 10> uid{};
  uid.fill(0xEE);
  t.check(reader.poll(uid.data(), uid.size()) == 0);  // no card
  iso14443a_card card = ClassicCard({0x0A, 0x00, 0x2C, 0x3D});
  chip.card = &card;
  t.check(reader.poll(uid.data(), uid.size()) == 4);
  const std::array<uint8_t, 10> expected = {0x0A, 0x00, 0x2C, 0x3D, 0, 0, 0, 0, 0, 0};
  t.check(uid == expected);  // binary UID, zero-filled after it
  card.current = iso14443a_card::state::idle;
  std::array<uint8_t, 3> small{};
  t.check(reader.poll(small.data(), small.size()) == 3);
  t.check(small[0] == 0x0A && small[2] == 0x2C);
  // A card that answers REQA but never completes the SELECT.
  chip.script = [](const std::vector<uint8_t>& frame, uint8_t) {
    return frame[0] == 0x26 ? Reply({0x04, 0x00}) : picc_reply{true, {}, 0, 0, 0};
  };
  t.check(reader.poll(uid.data(), uid.size()) == 0);
}

}  // namespace

void RunMfrc522Tests(Checker& t) {
  TestCrcCoprocessor(t);
  TestInit(t);
  TestVersionDump(t);
  TestSelectSingleSizeUid(t);
  TestSelectCascadedUids(t);
  TestSelectKnownUid(t);
  TestSelectCollision(t);
  TestSelectErrors(t);
  TestRequestAndWakeup(t);
  TestHaltErrors(t);
  TestCommunicateWithPicc(t);
  TestAuthenticateAndRead(t);
  TestDumpClassic1K(t);
  TestDumpClassic4KAndMini(t);
  TestDumpUltralight(t);
  TestReader(t);
}
