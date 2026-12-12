#pragma once

#include "arena/sim/Match.h"
#include "net/Net.h"

#include <map>

namespace arena {

// Verbindet ein Match mit einem ServerTransport. Das ist der "Host":
//   - Host-Spieler:      HostSession + lokaler Client ueber LoopbackHub (+ ENet fuer Mitspieler)
//   - Dedicated Server:  dieselbe HostSession ohne lokalen Spieler
// Das Spiel merkt keinen Unterschied.
class HostSession {
public:
    HostSession(ServerTransport& transport, Match& match, int snapshotEveryTicks = 2);

    // Netzwerk lesen, Spieltakte nachholen, Snapshots senden. dt = vergangene Sekunden.
    void update(double dt);

    int humanCount() const { return static_cast<int>(peerToPlayer_.size()); }
    Match& match() { return match_; }

private:
    void handle(const NetEvent& e);
    void onHello(int peer, ByteReader& r);
    void onInput(int peer, ByteReader& r);
    void onDisconnect(int peer);
    void sendInfoTo(int peer, int playerId);
    void sendSnapshots();
    void sendShots();

    ServerTransport& net_;
    Match& match_;
    int snapshotEvery_;
    double accumulator_ = 0.0;
    std::map<int, double> budget_;  // je Peer: erlaubte Pakete (Token-Bucket gegen Flut)
    std::map<int, int> peerToPlayer_;
};

}  // namespace arena
