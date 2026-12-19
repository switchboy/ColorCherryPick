#pragma once

// The keyboard's own description of itself: which key is assigned to each of its 126 lighting slots and which
// slots exist (docs/spike-2.md). Read-only queries, the same "fetch device info" packets the vendor tool and
// cherryrgb-rs send at the start of every run. Pure data and parsing, no I/O.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/PerKeyColors.h"
#include "core/Protocol.h"

namespace ccp::proto {

constexpr std::uint8_t kCmdInfo = 0x03;
constexpr std::uint8_t kCmdGetKeymap = 0x07;
constexpr std::uint8_t kCmdGetKeyIndexes = 0x1B;
constexpr std::size_t kInfoBytes = 0x22;

struct ReadQuery {
    std::uint8_t command;
    std::uint8_t length; // data bytes requested
    std::uint16_t offset;
};

// The 11 queries, in the order the vendor tool sends them: info, 7 x GetKeymap, 3 x GetKeyIndexes.
const std::vector<ReadQuery> &keyTableQueries();

// Query packet: [0]=id, [1..2]=checksum, [3]=command, [4]=length, [5..6]=offset (u16 LE), [7]=0.
Report readQuery(const ReadQuery &query);

// Replies carry the requested data from byte 8 and a checksum over the HEADER ONLY (bytes 3..7), not the
// data. (Replies to our write packets are checksummed over everything: see isValid().)
bool isValidReadReply(const Report &reply);

} // namespace ccp::proto

namespace ccp {

struct KeyTableEntry {
    std::uint8_t flags = 0;    // 0x20 typing key, 0x30 consumer key, 0xa0 special (Fn, Cherry key on the 00c4)
    std::uint8_t modifier = 0; // modifier bit for modifier keys; low byte of the usage for consumer keys
    std::uint8_t code = 0;     // HID keyboard-page usage for typing keys; high byte of the usage for consumer keys
    std::uint8_t index = 0xff; // from GetKeyIndexes: the slot number, or 0xff when the slot has no key
};

struct KeyTable {
    std::array<std::uint8_t, proto::kInfoBytes> info{};
    std::array<KeyTableEntry, proto::kKeySlots> entries{};

    bool hasKey(std::size_t slot) const { return slot < entries.size() && entries[slot].index != 0xff; }
    // The HID usage (keyboard page) of a typing or modifier key; nullopt for anything else.
    std::optional<std::uint8_t> hid(std::size_t slot) const;
    // The consumer page usage (calculator 0x0192, previous 0xB6, play/pause 0xCD, next 0xB5, ...).
    std::optional<std::uint16_t> consumerUsage(std::size_t slot) const;

    // Two reads of the same keyboard give equal tables: how a corrupted read is told from a true one.
    friend bool operator==(const KeyTable &a, const KeyTable &b) {
        if (a.info != b.info) return false;
        for (std::size_t i = 0; i < a.entries.size(); ++i) {
            const KeyTableEntry &x = a.entries[i], &y = b.entries[i];
            if (x.flags != y.flags || x.modifier != y.modifier || x.code != y.code || x.index != y.index) return false;
        }
        return true;
    }
};

// nullopt unless keymap is 126 x 3 bytes, indexes 126 bytes and info 34 bytes.
std::optional<KeyTable> parseKeyTable(const std::vector<std::uint8_t> &info, const std::vector<std::uint8_t> &keymap,
                                      const std::vector<std::uint8_t> &indexes);

// HID usage -> slot, for typing keys (flags 0x20) of slots that have a key. If a usage appears twice the first
// slot wins (on the 00c4, LCtrl is also listed at the Fn key's slot, which has other flags).
SlotMap slotMapFromKeyTable(const KeyTable &table);

std::optional<std::size_t> slotForConsumerUsage(const KeyTable &table, std::uint16_t usage);

} // namespace ccp
