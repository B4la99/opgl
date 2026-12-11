#include "arena/sim/Client.h"

#include "arena/sim/Protocol.h"
#include "core/Log.h"
#include "core/Transform.h"

#include <algorithm>
#include <cmath>

namespace arena {

ClientSession::ClientSession(ClientTransport& transport, MapProvider provider, const SimParams& params,
                             std::string playerName)
    : transport_(transport), provider_(std::move(provider)), params_(params), name_(std::move(playerName)) {}

void ClientSession::update() {
    std::vector<NetEvent> events;
    transport_.poll(events);
    for (const NetEvent& e : events) {
        switch (e.type) {
            case NetEvent::Type::Connect:
                if (!helloSent_) {
                    helloSent_ = true;
                    ByteWriter w;
                    w.u8(proto::Hello);
                    w.u16(proto::kVersion);
                    w.str(name_);
                    transport_.send(w.data, true);
                    status_ = "Warte auf Host ...";
                }
                break;
            case NetEvent::Type::Disconnect:
                if (!failed_) {
                    disconnected_ = true;
                    if (!joined_) {
                        failed_ = true;
                        status_ = "Verbindung fehlgeschlagen";
                    } else {
                        status_ = "Verbindung getrennt";
                    }
                }
                break;
            case NetEvent::Type::Receive:
                onMessage(e.data);
                break;
        }
    }
    transport_.flush();
}

void ClientSession::onMessage(const std::vector<uint8_t>& data) {
    ByteReader r(data);
    const uint8_t type = r.u8();
    if (!r.ok()) return;

    switch (type) {
        case proto::Welcome:
            onWelcome(r);
            break;
        case proto::Reject:
            failed_ = true;
            status_ = "Abgelehnt: " + r.str();
            break;
        case proto::Snapshot:
            if (joined_) onSnapshot(r);
            break;
        case proto::PlayerInfo: {
            const int id = r.u8();
            PlayerInfo info;
            info.bot = r.u8() != 0;
            info.name = r.str();
            if (r.ok()) infos_[id] = info;
            break;
        }
        case proto::PlayerLeft: {
            const int id = r.u8();
            infos_.erase(id);
            break;
        }
        case proto::Shot: {
            ShotEvent s;
            s.shooter = r.u8();
            s.from = r.vec3();
            s.to = r.vec3();
            const uint8_t hit = r.u8();
            s.hit = hit == 255 ? -1 : hit;
            if (r.ok() && shots_.size() < 64) shots_.push_back(s);
            break;
        }
        default:
            break;
    }
}

void ClientSession::onWelcome(ByteReader& r) {
    myId_ = r.u8();
    const int tickRate = r.u8();
    const std::string mapFile = r.str();
    const uint32_t tick = r.u32();
    if (!r.ok()) return;

    if (tickRate != kTickRate) {
        failed_ = true;
        status_ = "Host nutzt " + std::to_string(tickRate) + " Hz, wir " + std::to_string(kTickRate);
        return;
    }
    map_ = provider_ ? provider_(mapFile) : nullptr;
    if (!map_) {
        failed_ = true;
        status_ = "Karte fehlt: " + mapFile;
        transport_.disconnect();
        return;
    }
    estServerTick_ = static_cast<double>(tick);
    clockInit_ = true;
    joined_ = true;
    status_ = "Verbunden";
}

void ClientSession::onSnapshot(ByteReader& r) {
    const uint32_t tick = r.u32();
    const uint32_t ack = r.u32();
    const PlayerState authoritative = PlayerState::readFull(r);
    const int count = r.u8();
    if (!r.ok()) return;
    if (!std::isfinite(authoritative.pos.x) || !std::isfinite(authoritative.pos.y) || !std::isfinite(authoritative.pos.z)) return;  // kaputtes Paket

    Snap snap;
    snap.tick = tick;
    for (int i = 0; i < count; ++i) {
        RemotePlayer p;
        p.id = r.u8();
        p.state = PlayerState::readView(r);
        if (!r.ok()) return;
        snap.players.push_back(p);
    }
    if (!snaps_.empty() && static_cast<int32_t>(tick - snaps_.back().tick) <= 0) return;  // alt/doppelt
    snaps_.push_back(std::move(snap));
    while (snaps_.size() > 24) snaps_.pop_front();

    // Uhr: grob auf die Host-Zeit setzen, kleine Abweichungen langsam nachziehen
    if (!clockInit_ || std::fabs(static_cast<double>(tick) - estServerTick_) > 8.0)
        estServerTick_ = static_cast<double>(tick);
    else
        estServerTick_ += (static_cast<double>(tick) - estServerTick_) * 0.1;
    clockInit_ = true;

    // ---- Reconciliation: bestaetigte Eingaben verwerfen, Rest auf den Host-Zustand neu abspielen
    const PlayerState before = local_;
    while (!history_.empty() && static_cast<int32_t>(history_.front().seq - ack) <= 0) history_.pop_front();

    local_ = authoritative;
    prevLocal_ = local_;
    for (const InputCmd& cmd : history_) {
        prevLocal_ = local_;
        stepPlayer(local_, cmd, map_->world, params_, nullptr);
    }

    if (haveLocal_) {
        const glm::vec3 error = before.pos - local_.pos;
        if (glm::length(error) > 3.0f)
            correction_ = glm::vec3(0.0f);  // zu weit weg (Respawn/Teleport): hart setzen
        else
            correction_ += error;           // sanft ausblenden
    }
    haveLocal_ = true;
}

void ClientSession::sendInput(InputCmd cmd) {
    if (!joined_ || !map_) return;

    cmd.seq = ++seq_;
    history_.push_back(cmd);
    while (history_.size() > 180) history_.pop_front();

    // Erst nach dem ersten Snapshot vorhersagen (vorher kennen wir die Startposition nicht)
    if (haveLocal_) {
        prevLocal_ = local_;
        stepPlayer(local_, cmd, map_->world, params_, nullptr);
    }

    ByteWriter w;
    w.u8(proto::Input);
    const size_t n = std::min<size_t>(history_.size(), proto::kMaxInputsPerPacket);
    w.u8(static_cast<uint8_t>(n));
    for (size_t i = history_.size() - n; i < history_.size(); ++i) history_[i].write(w);
    transport_.send(w.data, false);
}

void ClientSession::advanceClock(double dt) {
    estServerTick_ += dt * kTickRate;
    correction_ *= static_cast<float>(std::exp(-12.0 * dt));
}

void ClientSession::remotes(std::vector<RemotePlayer>& out) const {
    out.clear();
    if (snaps_.empty()) return;

    const double rt = renderTick();
    const Snap& newest = snaps_.back();

    // Zwei Snapshots finden, die rt einschliessen
    const Snap* a = nullptr;
    const Snap* b = nullptr;
    if (rt >= static_cast<double>(newest.tick) || snaps_.size() == 1) {
        a = b = &newest;
    } else {
        for (size_t i = snaps_.size() - 1; i > 0; --i) {
            if (static_cast<double>(snaps_[i - 1].tick) <= rt) {
                a = &snaps_[i - 1];
                b = &snaps_[i];
                break;
            }
        }
        if (!a) a = b = &snaps_.front();
    }

    double t = 0.0;
    if (a != b && b->tick > a->tick) t = std::clamp((rt - static_cast<double>(a->tick)) / static_cast<double>(b->tick - a->tick), 0.0, 1.0);

    for (const RemotePlayer& pb : b->players) {
        RemotePlayer res = pb;
        if (a != b) {
            for (const RemotePlayer& pa : a->players) {
                if (pa.id != pb.id) continue;
                const float f = static_cast<float>(t);
                // Springt jemand weit (Respawn), nicht durch die Karte gleiten
                if (glm::length(pb.state.pos - pa.state.pos) < 8.0f) {
                    res.state.pos = glm::mix(pa.state.pos, pb.state.pos, f);
                    res.state.vel = glm::mix(pa.state.vel, pb.state.vel, f);
                    res.state.yaw = lerpAngle(pa.state.yaw, pb.state.yaw, f);
                    res.state.pitch = glm::mix(pa.state.pitch, pb.state.pitch, f);
                }
                break;
            }
        }
        out.push_back(res);
    }
}

std::vector<ShotEvent> ClientSession::takeShots() {
    std::vector<ShotEvent> out;
    out.swap(shots_);
    return out;
}

}  // namespace arena
