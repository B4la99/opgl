#include "net/Net.h"

#include "core/Log.h"

#include <enet/enet.h>

#include <set>

namespace {

int g_enetUsers = 0;

bool enetAcquire(std::string& err) {
    if (g_enetUsers == 0 && enet_initialize() != 0) {
        err = "enet_initialize fehlgeschlagen";
        return false;
    }
    ++g_enetUsers;
    return true;
}

void enetRelease() {
    if (--g_enetUsers == 0) enet_deinitialize();
}

constexpr enet_uint8 kReliableChannel = 0;
constexpr enet_uint8 kUnreliableChannel = 1;
// Obergrenzen fuer eingehende Pakete (Schutz vor Speicherflut). Der Server erwartet nur kleine Hello/Input-Pakete.
constexpr size_t kMaxServerRecv = 4096;
constexpr size_t kMaxClientRecv = 64 * 1024;

ENetPacket* makePacket(const std::vector<uint8_t>& data, bool reliable) {
    return enet_packet_create(data.data(), data.size(), reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
}

// ------------------------------------------------------------------------------------------
class EnetServer : public ServerTransport {
public:
    EnetServer(ENetHost* host) : host_(host) {}
    ~EnetServer() override {
        for (int id : connected_) enet_peer_disconnect_now(&host_->peers[id], 0);
        enet_host_destroy(host_);
        enetRelease();
    }

    void poll(std::vector<NetEvent>& out) override {
        ENetEvent ev;
        while (enet_host_service(host_, &ev, 0) > 0) {
            const int id = static_cast<int>(ev.peer - host_->peers);
            NetEvent e;
            e.peer = id;
            switch (ev.type) {
                case ENET_EVENT_TYPE_CONNECT:
                    connected_.insert(id);
                    e.type = NetEvent::Type::Connect;
                    out.push_back(std::move(e));
                    break;
                case ENET_EVENT_TYPE_RECEIVE:
                    if (ev.packet->dataLength > kMaxServerRecv) {
                        enet_packet_destroy(ev.packet);
                        break;
                    }
                    e.type = NetEvent::Type::Receive;
                    e.data.assign(ev.packet->data, ev.packet->data + ev.packet->dataLength);
                    enet_packet_destroy(ev.packet);
                    out.push_back(std::move(e));
                    break;
                case ENET_EVENT_TYPE_DISCONNECT:
                    connected_.erase(id);
                    e.type = NetEvent::Type::Disconnect;
                    out.push_back(std::move(e));
                    break;
                default:
                    break;
            }
        }
    }

    void send(int peer, const std::vector<uint8_t>& data, bool reliable) override {
        if (!connected_.count(peer) || data.empty()) return;
        enet_peer_send(&host_->peers[peer], reliable ? kReliableChannel : kUnreliableChannel,
                       makePacket(data, reliable));
    }

    void disconnect(int peer) override {
        if (connected_.count(peer)) enet_peer_disconnect(&host_->peers[peer], 0);
    }

    std::vector<int> peers() const override { return std::vector<int>(connected_.begin(), connected_.end()); }

    void flush() override { enet_host_flush(host_); }

private:
    ENetHost* host_;
    std::set<int> connected_;
};

// ------------------------------------------------------------------------------------------
class EnetClient : public ClientTransport {
public:
    EnetClient(ENetHost* host, ENetPeer* peer) : host_(host), peer_(peer) {}
    ~EnetClient() override {
        if (peer_ && state_ != State::Closed) enet_peer_disconnect_now(peer_, 0);
        enet_host_destroy(host_);
        enetRelease();
    }

    void poll(std::vector<NetEvent>& out) override {
        ENetEvent ev;
        while (enet_host_service(host_, &ev, 0) > 0) {
            NetEvent e;
            switch (ev.type) {
                case ENET_EVENT_TYPE_CONNECT:
                    state_ = State::Connected;
                    e.type = NetEvent::Type::Connect;
                    out.push_back(std::move(e));
                    break;
                case ENET_EVENT_TYPE_RECEIVE:
                    if (ev.packet->dataLength > kMaxClientRecv) {
                        enet_packet_destroy(ev.packet);
                        break;
                    }
                    e.type = NetEvent::Type::Receive;
                    e.data.assign(ev.packet->data, ev.packet->data + ev.packet->dataLength);
                    enet_packet_destroy(ev.packet);
                    out.push_back(std::move(e));
                    break;
                case ENET_EVENT_TYPE_DISCONNECT:
                    state_ = State::Closed;
                    e.type = NetEvent::Type::Disconnect;
                    out.push_back(std::move(e));
                    break;
                default:
                    break;
            }
        }
        // Verbindungsaufbau gescheitert: ENet meldet das als DISCONNECT, bei Timeout evtl. erst spaeter
    }

    void send(const std::vector<uint8_t>& data, bool reliable) override {
        if (state_ == State::Closed || data.empty()) return;
        enet_peer_send(peer_, reliable ? kReliableChannel : kUnreliableChannel, makePacket(data, reliable));
    }

    void disconnect() override {
        if (state_ == State::Closed) return;
        enet_peer_disconnect(peer_, 0);
        enet_host_flush(host_);
    }

    bool connected() const override { return state_ == State::Connected; }
    float rttMs() const override { return state_ == State::Connected ? static_cast<float>(peer_->roundTripTime) : 0.0f; }
    void flush() override { enet_host_flush(host_); }

private:
    enum class State { Connecting, Connected, Closed };
    ENetHost* host_;
    ENetPeer* peer_;
    State state_ = State::Connecting;
};

// ------------------------------------------------------------------------------------------
class LoopbackClient : public ClientTransport {
public:
    explicit LoopbackClient(std::shared_ptr<net_detail::Link> link) : link_(std::move(link)) {}
    ~LoopbackClient() override { link_->clientClosed = true; }

    void poll(std::vector<NetEvent>& out) override {
        if (!link_->clientConnectReported) {
            link_->clientConnectReported = true;
            NetEvent e;
            e.type = NetEvent::Type::Connect;
            out.push_back(std::move(e));
        }
        while (!link_->toClient.empty()) {
            NetEvent e;
            e.type = NetEvent::Type::Receive;
            e.data = std::move(link_->toClient.front());
            link_->toClient.pop_front();
            out.push_back(std::move(e));
        }
        if (link_->serverClosed && !link_->closeReportedToClient) {
            link_->closeReportedToClient = true;
            NetEvent e;
            e.type = NetEvent::Type::Disconnect;
            out.push_back(std::move(e));
        }
    }

    void send(const std::vector<uint8_t>& data, bool) override {
        if (connected()) link_->toServer.push_back(data);
    }
    void disconnect() override { link_->clientClosed = true; }
    bool connected() const override { return !link_->serverClosed && !link_->clientClosed; }

private:
    std::shared_ptr<net_detail::Link> link_;
};

}  // namespace

std::unique_ptr<ServerTransport> createEnetServer(uint16_t port, int maxClients, std::string& err) {
    if (!enetAcquire(err)) return nullptr;
    ENetAddress address;
    address.host = ENET_HOST_ANY;
    address.port = port;
    ENetHost* host = enet_host_create(&address, static_cast<size_t>(maxClients), 2, 0, 0);
    if (!host) {
        err = "Port " + std::to_string(port) + " kann nicht geoeffnet werden (belegt?)";
        enetRelease();
        return nullptr;
    }
    LOG_INFO("Server lauscht auf UDP-Port %u", static_cast<unsigned>(port));
    return std::make_unique<EnetServer>(host);
}

std::unique_ptr<ClientTransport> createEnetClient(const std::string& hostName, uint16_t port, std::string& err) {
    if (!enetAcquire(err)) return nullptr;
    ENetHost* host = enet_host_create(nullptr, 1, 2, 0, 0);
    if (!host) {
        err = "ENet-Client konnte nicht erstellt werden";
        enetRelease();
        return nullptr;
    }
    ENetAddress address;
    if (enet_address_set_host(&address, hostName.c_str()) != 0) {
        err = "Adresse nicht aufloesbar: " + hostName;
        enet_host_destroy(host);
        enetRelease();
        return nullptr;
    }
    address.port = port;
    ENetPeer* peer = enet_host_connect(host, &address, 2, 0);
    if (!peer) {
        err = "Verbindung konnte nicht gestartet werden";
        enet_host_destroy(host);
        enetRelease();
        return nullptr;
    }
    return std::make_unique<EnetClient>(host, peer);
}

// ---- LoopbackHub -------------------------------------------------------------------------
std::unique_ptr<ClientTransport> LoopbackHub::connect() {
    auto link = std::make_shared<net_detail::Link>();
    links_.push_back(link);
    return std::make_unique<LoopbackClient>(link);
}

void LoopbackHub::poll(std::vector<NetEvent>& out) {
    for (size_t i = 0; i < links_.size(); ++i) {
        net_detail::Link& l = *links_[i];
        if (l.serverClosed) continue;
        if (!l.connectReported) {
            l.connectReported = true;
            NetEvent e;
            e.type = NetEvent::Type::Connect;
            e.peer = static_cast<int>(i);
            out.push_back(std::move(e));
        }
        while (!l.toServer.empty()) {
            NetEvent e;
            e.type = NetEvent::Type::Receive;
            e.peer = static_cast<int>(i);
            e.data = std::move(l.toServer.front());
            l.toServer.pop_front();
            out.push_back(std::move(e));
        }
        if (l.clientClosed && !l.closeReportedToServer) {
            l.closeReportedToServer = true;
            NetEvent e;
            e.type = NetEvent::Type::Disconnect;
            e.peer = static_cast<int>(i);
            out.push_back(std::move(e));
        }
    }
}

void LoopbackHub::send(int peer, const std::vector<uint8_t>& data, bool) {
    if (peer < 0 || static_cast<size_t>(peer) >= links_.size()) return;
    net_detail::Link& l = *links_[static_cast<size_t>(peer)];
    if (!l.serverClosed && !l.clientClosed) l.toClient.push_back(data);
}

void LoopbackHub::disconnect(int peer) {
    if (peer < 0 || static_cast<size_t>(peer) >= links_.size()) return;
    links_[static_cast<size_t>(peer)]->serverClosed = true;
}

std::vector<int> LoopbackHub::peers() const {
    std::vector<int> out;
    for (size_t i = 0; i < links_.size(); ++i)
        if (links_[i]->connectReported && !links_[i]->serverClosed && !links_[i]->clientClosed)
            out.push_back(static_cast<int>(i));
    return out;
}

// ---- MultiServer -------------------------------------------------------------------------
void MultiServer::poll(std::vector<NetEvent>& out) {
    for (size_t c = 0; c < children_.size(); ++c) {
        std::vector<NetEvent> events;
        children_[c]->poll(events);
        for (NetEvent& e : events) {
            e.peer += static_cast<int>(c) * kStride;
            out.push_back(std::move(e));
        }
    }
}

void MultiServer::send(int peer, const std::vector<uint8_t>& data, bool reliable) {
    const size_t c = static_cast<size_t>(peer / kStride);
    if (c < children_.size()) children_[c]->send(peer % kStride, data, reliable);
}

void MultiServer::disconnect(int peer) {
    const size_t c = static_cast<size_t>(peer / kStride);
    if (c < children_.size()) children_[c]->disconnect(peer % kStride);
}

std::vector<int> MultiServer::peers() const {
    std::vector<int> out;
    for (size_t c = 0; c < children_.size(); ++c)
        for (int p : children_[c]->peers()) out.push_back(static_cast<int>(c) * kStride + p);
    return out;
}

void MultiServer::flush() {
    for (ServerTransport* c : children_) c->flush();
}
