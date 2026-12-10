#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

// Netzwerk-Schicht: schickt nur Bytes. Was drin steht, entscheidet das Spiel.
// Es gibt drei Transporte mit derselben Schnittstelle:
//   - ENet (UDP, echtes Netzwerk)
//   - Loopback (im selben Prozess, fuer den Host-Spieler und fuer Tests)
//   - MultiServer (mehrere Server-Transporte gleichzeitig, z.B. Loopback + ENet)

struct NetEvent {
    enum class Type { Connect, Disconnect, Receive };
    Type type = Type::Receive;
    int peer = 0;
    std::vector<uint8_t> data;
};

class ServerTransport {
public:
    virtual ~ServerTransport() = default;

    virtual void poll(std::vector<NetEvent>& out) = 0;
    virtual void send(int peer, const std::vector<uint8_t>& data, bool reliable) = 0;
    virtual void disconnect(int peer) = 0;
    virtual std::vector<int> peers() const = 0;
    virtual void flush() {}

    void broadcast(const std::vector<uint8_t>& data, bool reliable) {
        for (int p : peers()) send(p, data, reliable);
    }
};

class ClientTransport {
public:
    virtual ~ClientTransport() = default;

    virtual void poll(std::vector<NetEvent>& out) = 0;
    virtual void send(const std::vector<uint8_t>& data, bool reliable) = 0;
    virtual void disconnect() = 0;
    virtual bool connected() const = 0;
    virtual float rttMs() const { return 0.0f; }
    virtual void flush() {}
};

// UDP ueber ENet. Bei Fehler: nullptr und `err` gefuellt.
std::unique_ptr<ServerTransport> createEnetServer(uint16_t port, int maxClients, std::string& err);
std::unique_ptr<ClientTransport> createEnetClient(const std::string& host, uint16_t port, std::string& err);

// ---- Loopback ----------------------------------------------------------------------------
namespace net_detail {
struct Link {
    std::deque<std::vector<uint8_t>> toServer;
    std::deque<std::vector<uint8_t>> toClient;
    bool connectReported = false;
    bool clientConnectReported = false;
    bool serverClosed = false;
    bool clientClosed = false;
    bool closeReportedToServer = false;
    bool closeReportedToClient = false;
};
}  // namespace net_detail

class LoopbackHub : public ServerTransport {
public:
    // Erzeugt einen Client, der mit diesem "Server" im selben Prozess verbunden ist
    std::unique_ptr<ClientTransport> connect();

    void poll(std::vector<NetEvent>& out) override;
    void send(int peer, const std::vector<uint8_t>& data, bool reliable) override;
    void disconnect(int peer) override;
    std::vector<int> peers() const override;

private:
    std::vector<std::shared_ptr<net_detail::Link>> links_;
};

// ---- Mehrere Server-Transporte als einer -------------------------------------------------
class MultiServer : public ServerTransport {
public:
    // Der Transport muss laenger leben als der MultiServer
    void add(ServerTransport* transport) { children_.push_back(transport); }

    void poll(std::vector<NetEvent>& out) override;
    void send(int peer, const std::vector<uint8_t>& data, bool reliable) override;
    void disconnect(int peer) override;
    std::vector<int> peers() const override;
    void flush() override;

private:
    static constexpr int kStride = 1000000;
    std::vector<ServerTransport*> children_;
};
