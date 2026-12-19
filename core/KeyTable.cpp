#include "core/KeyTable.h"

namespace ccp {

namespace proto {

const std::vector<ReadQuery> &keyTableQueries() {
    static const std::vector<ReadQuery> queries = {
        {kCmdInfo, 0x22, 0x0000},
        {kCmdGetKeymap, 0x38, 0x0000}, {kCmdGetKeymap, 0x38, 0x0038}, {kCmdGetKeymap, 0x38, 0x0070},
        {kCmdGetKeymap, 0x38, 0x00a8}, {kCmdGetKeymap, 0x38, 0x00e0}, {kCmdGetKeymap, 0x38, 0x0118},
        {kCmdGetKeymap, 0x2a, 0x0150},
        {kCmdGetKeyIndexes, 0x38, 0x0000}, {kCmdGetKeyIndexes, 0x38, 0x0038}, {kCmdGetKeyIndexes, 0x0e, 0x0070},
    };
    return queries;
}

Report readQuery(const ReadQuery &query) {
    Report r{};
    r[0] = kReportId;
    r[3] = query.command;
    r[4] = query.length;
    r[5] = static_cast<std::uint8_t>(query.offset & 0xff);
    r[6] = static_cast<std::uint8_t>(query.offset >> 8);
    const std::uint16_t sum = static_cast<std::uint16_t>(r[3] + r[4] + r[5] + r[6] + r[7]);
    r[1] = static_cast<std::uint8_t>(sum & 0xff);
    r[2] = static_cast<std::uint8_t>(sum >> 8);
    return r;
}

bool isValidReadReply(const Report &reply) {
    if (reply[0] != kReportId) return false;
    if (reply[4] > kReportSize - 8) return false; // data starts at byte 8: a longer claim cannot fit the report
    std::uint16_t sum = 0;
    for (std::size_t i = 3; i <= 7; ++i) sum = static_cast<std::uint16_t>(sum + reply[i]);
    return static_cast<std::uint16_t>(reply[1] | (reply[2] << 8)) == sum;
}

} // namespace proto

std::optional<std::uint8_t> KeyTable::hid(std::size_t slot) const {
    if (slot >= entries.size() || entries[slot].flags != 0x20) return std::nullopt;
    const KeyTableEntry &e = entries[slot];
    if (e.code != 0) return e.code;
    // A modifier key: one bit of the modifier byte, usages 0xE0 (LCtrl) .. 0xE7 (RWin).
    for (int bit = 0; bit < 8; ++bit)
        if (e.modifier == (1u << bit)) return static_cast<std::uint8_t>(0xE0 + bit);
    return std::nullopt;
}

std::optional<std::uint16_t> KeyTable::consumerUsage(std::size_t slot) const {
    if (slot >= entries.size() || entries[slot].flags != 0x30) return std::nullopt;
    return static_cast<std::uint16_t>((entries[slot].code << 8) | entries[slot].modifier);
}

std::optional<KeyTable> parseKeyTable(const std::vector<std::uint8_t> &info, const std::vector<std::uint8_t> &keymap,
                                      const std::vector<std::uint8_t> &indexes) {
    if (info.size() != proto::kInfoBytes || keymap.size() != proto::kKeySlots * 3 ||
        indexes.size() != proto::kKeySlots)
        return std::nullopt;
    KeyTable t;
    std::copy(info.begin(), info.end(), t.info.begin());
    for (std::size_t i = 0; i < proto::kKeySlots; ++i) {
        // The app places a colour by the position of the entry. That is the entry's own index on the 00c4 (checked on the
        // real capture). A table that numbers its keys any other way was never verified, so it is not used.
        if (indexes[i] != 0xff && indexes[i] != i) return std::nullopt;
        t.entries[i] = {keymap[3 * i], keymap[3 * i + 1], keymap[3 * i + 2], indexes[i]};
    }
    return t;
}

SlotMap slotMapFromKeyTable(const KeyTable &table) {
    SlotMap map;
    for (std::size_t slot = 0; slot < table.entries.size(); ++slot) {
        if (!table.hasKey(slot)) continue;
        if (const auto hid = table.hid(slot)) map.emplace(*hid, slot); // emplace keeps the first
    }
    return map;
}

std::optional<std::size_t> slotForConsumerUsage(const KeyTable &table, std::uint16_t usage) {
    for (std::size_t slot = 0; slot < table.entries.size(); ++slot)
        if (table.hasKey(slot) && table.consumerUsage(slot) == usage) return slot;
    return std::nullopt;
}

} // namespace ccp
