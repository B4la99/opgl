#include "arena/sim/Host.h"

#include "arena/sim/Protocol.h"
#include "core/Log.h"

namespace arena {

HostSession::HostSession(ServerTransport& transport, Match& match, int snapshotEveryTicks)
    : net_(transport), match_(match), snapshotEvery_(snapshotEveryTicks < 1 ? 1 : snapshotEveryTicks) {}

void HostSession::update(double dt) {
    std::vector<NetEvent> events;
    net_.poll(events);
    for (const NetEvent& e : events) handle(e);

    accumulator_ += dt > 0.25 ? 0.25 : dt;
    while (accumulator_ >= kDt) {
        accumulator_ -= kDt;
        match_.tick();
        if (match_.tickCount() % static_cast<uint32_t>(snapshotEvery_) == 0) sendSnapshots();
        sendShots();
    }
    net_.flush();
}

void HostSession::handle(const NetEvent& e) {
    switch (e.type) {
        case NetEvent::Type::Connect:
            break;  // wir warten auf Hello
        case NetEvent::Type::Disconnect:
            onDisconnect(e.peer);
            break;
        case NetEvent::Type::Receive: {
            ByteReader r(e.data);
            const uint8_t type = r.u8();
            if (!r.ok()) break;
            if (type == proto::Hello) onHello(e.peer, r);
            else if (type == proto::Input) onInput(e.peer, r);
            break;
        }
    }
}

void HostSession::onHello(int peer, ByteReader& r) {
    if (peerToPlayer_.count(peer)) return;  // doppeltes Hello

    const uint16_t version = r.u16();
    std::string name = r.str();
    if (!r.ok()) return;

    auto reject = [&](const std::string& reason) {
        ByteWriter w;
        w.u8(proto::Reject);
        w.str(reason);
        net_.send(peer, w.data, true);
        net_.flush();
        net_.disconnect(peer);
    };

    if (version != proto::kVersion) {
        reject("Falsche Version (Host " + std::to_string(proto::kVersion) + ", du " + std::to_string(version) + ")");
        return;
    }
    if (name.empty()) name = "Spieler";

    const int id = match_.addPlayer(name, false);
    if (id < 0) {
        reject("Match ist voll");
        return;
    }
    peerToPlayer_[peer] = id;
    LOG_INFO("%s ist beigetreten (id %d)", name.c_str(), id);

    ByteWriter w;
    w.u8(proto::Welcome);
    w.u8(static_cast<uint8_t>(id));
    w.u8(static_cast<uint8_t>(kTickRate));
    w.str(match_.map().file);
    w.u32(match_.tickCount());
    net_.send(peer, w.data, true);

    // Alle bekannten Spieler dem Neuen melden, den Neuen allen anderen
    for (int pid : match_.playerIds()) sendInfoTo(peer, pid);
    for (const auto& kv : peerToPlayer_)
        if (kv.first != peer) sendInfoTo(kv.first, id);
}

void HostSession::sendInfoTo(int peer, int playerId) {
    ByteWriter w;
    w.u8(proto::PlayerInfo);
    w.u8(static_cast<uint8_t>(playerId));
    w.u8(match_.isBot(playerId) ? 1 : 0);
    w.str(match_.name(playerId));
    net_.send(peer, w.data, true);
}

void HostSession::onInput(int peer, ByteReader& r) {
    const auto it = peerToPlayer_.find(peer);
    if (it == peerToPlayer_.end()) return;
    const int count = r.u8();
    for (int i = 0; i < count && i < 32; ++i) {
        const InputCmd cmd = InputCmd::read(r);
        if (!r.ok()) return;
        match_.pushInput(it->second, cmd);
    }
}

void HostSession::onDisconnect(int peer) {
    const auto it = peerToPlayer_.find(peer);
    if (it == peerToPlayer_.end()) return;
    const int id = it->second;
    LOG_INFO("%s hat das Match verlassen", match_.name(id).c_str());
    peerToPlayer_.erase(it);
    match_.removePlayer(id);

    ByteWriter w;
    w.u8(proto::PlayerLeft);
    w.u8(static_cast<uint8_t>(id));
    for (const auto& kv : peerToPlayer_) net_.send(kv.first, w.data, true);
}

void HostSession::sendSnapshots() {
    const std::vector<int> ids = match_.playerIds();
    for (const auto& kv : peerToPlayer_) {
        const int self = kv.second;
        if (!match_.has(self)) continue;

        ByteWriter w;
        w.u8(proto::Snapshot);
        w.u32(match_.tickCount());
        w.u32(match_.lastProcessedSeq(self));
        match_.state(self).writeFull(w);

        const size_t countPos = w.data.size();
        w.u8(0);
        uint8_t count = 0;
        for (int id : ids) {
            if (id == self) continue;
            w.u8(static_cast<uint8_t>(id));
            match_.state(id).writeView(w);
            ++count;
        }
        w.data[countPos] = count;
        net_.send(kv.first, w.data, false);
    }
}

void HostSession::sendShots() {
    for (const ShotEvent& s : match_.takeShots()) {
        ByteWriter w;
        w.u8(proto::Shot);
        w.u8(s.shooter);
        w.vec3(s.from);
        w.vec3(s.to);
        w.u8(s.hit < 0 ? 255 : static_cast<uint8_t>(s.hit));
        for (const auto& kv : peerToPlayer_) net_.send(kv.first, w.data, false);
    }
}

}  // namespace arena
