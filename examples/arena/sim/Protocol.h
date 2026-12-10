#pragma once

#include <cstdint>

namespace arena::proto {

// Version hochzaehlen, sobald sich das Nachrichtenformat aendert (Client und Host muessen passen)
constexpr uint16_t kVersion = 1;

enum Msg : uint8_t {
    // Client -> Host
    Hello = 1,   // u16 version, str name
    Input = 2,   // u8 count, count x InputCmd (die letzten, gegen Paketverlust)

    // Host -> Client
    Welcome = 10,     // u8 yourId, u8 tickRate, str mapFile, u32 tick
    Reject = 11,      // str reason
    Snapshot = 12,    // u32 tick, u32 ackSeq, PlayerState(full), u8 count, count x (u8 id, PlayerState(view))
    PlayerInfo = 13,  // u8 id, u8 isBot, str name
    PlayerLeft = 14,  // u8 id
    Shot = 15,        // u8 shooter, vec3 from, vec3 to, u8 hit (255 = keiner)
};

constexpr int kMaxInputsPerPacket = 8;

}  // namespace arena::proto
