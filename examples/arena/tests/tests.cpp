// Tests ohne Fenster und ohne OpenGL. Aufruf: tests [projektordner]
// Laeuft Simulation, Kampf, Bots, Netcode (Loopback und echtes UDP), glTF-Laden und Animation.

#include "arena/sim/Client.h"
#include "arena/sim/GameData.h"
#include "arena/sim/Host.h"
#include "arena/sim/Match.h"
#include "arena/sim/Protocol.h"
#include "arena/sim/Sim.h"
#include "resources/Animator.h"
#include "resources/AssetFiles.h"
#include "core/Bytes.h"
#include "physics/Collision.h"
#include "core/Config.h"
#include "core/Ecs.h"
#include "resources/Model.h"
#include "net/Net.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace arena;

// ---- Mini-Framework ------------------------------------------------------------------------------
struct TestCase {
    const char* name;
    std::function<void()> fn;
};
static std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}
static int g_failures = 0;
static int g_checks = 0;
static bool g_skipped = false;
static std::string g_root;

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};
#define TEST(name)                                  \
    static void test_##name();                      \
    static Registrar reg_##name(#name, test_##name); \
    static void test_##name()

#define CHECK(cond)                                                                   \
    do {                                                                              \
        ++g_checks;                                                                   \
        if (!(cond)) {                                                                \
            ++g_failures;                                                             \
            std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
        }                                                                             \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                                              \
    do {                                                                                                   \
        ++g_checks;                                                                                        \
        const double va = static_cast<double>(a), vb = static_cast<double>(b);                             \
        if (!(std::fabs(va - vb) <= static_cast<double>(eps))) {                                           \
            ++g_failures;                                                                                  \
            std::printf("    FAIL %s:%d: %s ~ %s  (%g vs %g)\n", __FILE__, __LINE__, #a, #b, va, vb);      \
        }                                                                                                  \
    } while (0)

static bool finite3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// ---- Testkarte -------------------------------------------------------------------------------------
static const char* kTestMap = R"(
[map]
name = Test
[box floor]
pos = 0, -0.5, 0
size = 200, 1, 200
[box wall]
pos = 3.5, 5, 0
size = 1, 10, 80
[spawn]
pos = 0, 0.1, 0
yaw = 0
[spawn]
pos = 10, 0.1, 0
yaw = 1
[spawn]
pos = -10, 0.1, 5
yaw = 2
[spawn]
pos = 5, 0.1, -12
yaw = 3
)";

static ArenaMap testMap() {
    ArenaMap m;
    std::string err;
    m.file = "maps/test.map";
    const bool ok = ArenaMap::parse(kTestMap, m, err);
    if (!ok) std::printf("    Testkarte: %s\n", err.c_str());
    return m;
}

static InputCmd cmdOf(uint32_t seq, float yaw, uint8_t buttons, int mz = 0, int mx = 0, float pitch = 0.0f) {
    InputCmd c;
    c.seq = seq;
    c.yaw = yaw;
    c.pitch = pitch;
    c.buttons = buttons;
    c.moveZ = static_cast<int8_t>(mz);
    c.moveX = static_cast<int8_t>(mx);
    return c;
}

static PlayerState groundedPlayer(const ArenaMap& map, const SimParams& p, glm::vec3 pos = glm::vec3(0.0f)) {
    PlayerState s = makeSpawnState(pos + glm::vec3(0.0f, 0.5f, 0.0f), 0.0f, p.combat);
    uint32_t seq = 0;
    for (int i = 0; i < 60; ++i) stepPlayer(s, cmdOf(++seq, 0.0f, 0), map.world, p, nullptr);
    return s;
}

// ---- Basis -----------------------------------------------------------------------------------------
TEST(config_parsing) {
    Config c;
    const int bad = c.parse(
        "; Kommentar\n"
        "# auch einer\n"
        "[a]\n"
        "x = 1.5\n"
        "name = Hallo Welt ; Rest\n"
        "flag = yes\n"
        "pos = 1, 2.5, -3\n"
        "kaputt ohne gleich\n"
        "[box eins]\n"
        "n = 1\n"
        "[box zwei]\n"
        "n = 2\n"
        "[boxing]\n");
    CHECK(bad == 1);
    CHECK_NEAR(c.getFloat("a", "x", 0), 1.5, 1e-6);
    CHECK(c.getString("a", "name", "") == "Hallo Welt");
    CHECK(c.getBool("a", "flag", false));
    const glm::vec3 v = c.getVec3("a", "pos", glm::vec3(0));
    CHECK_NEAR(v.y, 2.5, 1e-6);
    CHECK_NEAR(v.z, -3.0, 1e-6);
    CHECK_NEAR(c.getFloat("a", "fehlt", 7.0f), 7.0, 1e-6);
    CHECK(c.withPrefix("box ").size() == 2);
}

TEST(bytes_roundtrip) {
    ByteWriter w;
    w.u8(200);
    w.u16(65000);
    w.u32(4000000000u);
    w.f32(-1.25f);
    w.vec3(glm::vec3(1, 2, 3));
    w.str("Bela");
    ByteReader r(w.data);
    CHECK(r.u8() == 200);
    CHECK(r.u16() == 65000);
    CHECK(r.u32() == 4000000000u);
    CHECK_NEAR(r.f32(), -1.25, 1e-9);
    CHECK_NEAR(r.vec3().z, 3.0, 1e-9);
    CHECK(r.str() == "Bela");
    CHECK(r.ok());
    r.u32();  // zu viel gelesen
    CHECK(!r.ok());
}

TEST(state_serialization) {
    PlayerState s;
    s.pos = {1, 2, 3};
    s.vel = {4, 5, 6};
    s.yaw = 1.5f;
    s.motion = Motion::WallRun;
    s.wallNormal = {-1, 0, 0};
    s.health = 55;
    s.combo = 2;
    s.kills = 7;
    s.deaths = 3;
    ByteWriter w;
    s.writeFull(w);
    ByteReader r(w.data);
    const PlayerState t = PlayerState::readFull(r);
    CHECK(r.ok());
    CHECK_NEAR(t.pos.y, 2, 1e-9);
    CHECK(t.motion == Motion::WallRun);
    CHECK_NEAR(t.health, 55, 1e-9);
    CHECK(t.kills == 7 && t.deaths == 3 && t.combo == 2);

    ByteWriter w2;
    s.writeView(w2);
    ByteReader r2(w2.data);
    const PlayerState v = PlayerState::readView(r2);
    CHECK(r2.ok());
    CHECK_NEAR(v.vel.z, 6, 1e-9);
    CHECK(w2.data.size() < w.data.size());

    InputCmd c = cmdOf(9, 1.0f, BtnJump | BtnShoot, 127, -127, 0.3f);
    ByteWriter w3;
    c.write(w3);
    ByteReader r3(w3.data);
    const InputCmd d = InputCmd::read(r3);
    CHECK(d.seq == 9 && d.moveX == -127 && d.moveZ == 127 && d.buttons == (BtnJump | BtnShoot));
}

TEST(assets_layering) {
    const fs::path tmp = fs::temp_directory_path() / "arena_test_assets";
    fs::remove_all(tmp);
    fs::create_directories(tmp / "base" / "textures");
    fs::create_directories(tmp / "packs" / "a" / "textures");
    fs::create_directories(tmp / "packs" / "b" / "textures");
    fs::create_directories(tmp / "packs" / "_aus" / "textures");
    auto write = [](const fs::path& p, const std::string& s) {
        std::ofstream f(p, std::ios::binary);
        f << s;
    };
    write(tmp / "base" / "textures" / "x.txt", "base");
    write(tmp / "base" / "textures" / "nur_base.txt", "nb");
    write(tmp / "packs" / "a" / "textures" / "x.txt", "pack-a");
    write(tmp / "packs" / "b" / "textures" / "x.txt", "pack-b");
    write(tmp / "packs" / "_aus" / "textures" / "x.txt", "deaktiviert");
    write(tmp / "packs" / "a" / "textures" / "nur_a.txt", "na");

    AssetFiles assets;
    CHECK(assets.mount(tmp / "base"));
    CHECK(assets.mountPacks(tmp / "packs") == 2);  // _aus wird uebersprungen
    std::string s;
    CHECK(assets.readText("textures/x.txt", s) && s == "pack-b");  // spaeter = hoehere Prioritaet
    CHECK(assets.readText("textures/nur_base.txt", s) && s == "nb");
    CHECK(assets.readText("textures/nur_a.txt", s) && s == "na");
    CHECK(!assets.exists("../x"));
    CHECK(!assets.exists("/etc/passwd"));
    CHECK(!assets.exists("textures/../../x"));
    CHECK(assets.list("textures", ".txt").size() == 3);
    fs::remove_all(tmp);
}

TEST(ecs_basics) {
    struct Pos {
        float x = 0;
    };
    struct Vel {
        float v = 0;
    };
    World w;
    const Entity a = w.create();
    const Entity b = w.create();
    const Entity c = w.create();
    w.add<Pos>(a, Pos{1});
    w.add<Pos>(b, Pos{2});
    w.add<Pos>(c, Pos{3});
    w.add<Vel>(b, Vel{10});
    CHECK(w.count<Pos>() == 3);

    int both = 0;
    w.each<Pos, Vel>([&](Entity e, Pos& p, Vel& v) {
        both++;
        CHECK(e == b);
        p.x += v.v;
    });
    CHECK(both == 1);
    CHECK_NEAR(w.get<Pos>(b)->x, 12, 1e-9);

    w.destroy(a);
    CHECK(!w.alive(a));
    CHECK(w.get<Pos>(a) == nullptr);
    CHECK(w.count<Pos>() == 2);
    CHECK_NEAR(w.get<Pos>(c)->x, 3, 1e-9);  // nach dem Entfernen noch korrekt zugeordnet

    const Entity d = w.create();  // Slot von a wird wiederverwendet
    CHECK(d == a);
    CHECK(!w.has<Pos>(d));
}

TEST(collision) {
    StaticWorld world;
    world.boxes.push_back(AABB{{-50, -1, -50}, {50, 0, 50}});
    world.boxes.push_back(AABB{{5, 0, -50}, {6, 10, 50}});

    RayHit hit;
    CHECK(world.raycast({0, 1, 0}, {1, 0, 0}, 100, hit));
    CHECK_NEAR(hit.t, 5.0, 1e-4);
    CHECK_NEAR(hit.normal.x, -1.0, 1e-6);
    CHECK(!world.raycast({0, 1, 0}, {-1, 0, 0}, 20, hit));
    CHECK(world.raycast({0, 5, 0}, {0, -1, 0}, 100, hit));
    CHECK_NEAR(hit.t, 5.0, 1e-4);

    // Fallen und landen
    glm::vec3 c(0, 3, 0);
    const glm::vec3 h(0.35f, 0.9f, 0.35f);
    MoveResult r = world.move(c, h, glm::vec3(0, -10, 0));
    CHECK(r.landed);
    CHECK_NEAR(c.y, 0.9, 0.01);

    // Gegen die Wand laufen: wird gestoppt, Normale zeigt weg von der Wand
    c = glm::vec3(0, 0.9f + 0.002f, 0);
    r = world.move(c, h, glm::vec3(20, 0, 0));
    CHECK(r.hitX);
    CHECK(r.hitWall());
    CHECK_NEAR(r.wallNormal.x, -1.0, 1e-6);
    CHECK_NEAR(c.x, 5.0 - 0.35, 0.01);

    // Schnell genug fuer Tunneln
    c = glm::vec3(0, 3, 0);
    r = world.move(c, h, glm::vec3(0, -200, 0));
    CHECK(c.y > 0.0f);
}

// ---- Bewegung --------------------------------------------------------------------------------------
TEST(movement_ground_and_jump) {
    const ArenaMap map = testMap();
    SimParams p;
    PlayerState s = makeSpawnState({0, 5, 0}, 0.0f, p.combat);
    uint32_t seq = 0;
    for (int i = 0; i < 120; ++i) stepPlayer(s, cmdOf(++seq, 0, 0), map.world, p, nullptr);
    CHECK(s.motion == Motion::Ground);
    CHECK_NEAR(s.pos.y, 0.0, 0.02);

    // Laufen (yaw 0 = nach -z)
    const float z0 = s.pos.z;
    for (int i = 0; i < 60; ++i) stepPlayer(s, cmdOf(++seq, 0, 0, 127), map.world, p, nullptr);
    CHECK(s.pos.z < z0 - 5.0f);
    CHECK_NEAR(glm::length(glm::vec2(s.vel.x, s.vel.z)), p.move.moveSpeed, 0.05);

    // Schraeg laufen ist nicht schneller
    for (int i = 0; i < 60; ++i) stepPlayer(s, cmdOf(++seq, 0, 0, 127, 127), map.world, p, nullptr);
    CHECK(glm::length(glm::vec2(s.vel.x, s.vel.z)) <= p.move.moveSpeed + 0.05f);

    // Bremsen
    for (int i = 0; i < 30; ++i) stepPlayer(s, cmdOf(++seq, 0, 0), map.world, p, nullptr);
    CHECK(glm::length(glm::vec2(s.vel.x, s.vel.z)) < 0.01f);

    // Springen: Hoehe ~ v^2 / 2g
    float peak = 0;
    stepPlayer(s, cmdOf(++seq, 0, BtnJump), map.world, p, nullptr);
    for (int i = 0; i < 80; ++i) {
        stepPlayer(s, cmdOf(++seq, 0, 0), map.world, p, nullptr);
        peak = std::max(peak, s.pos.y);
    }
    const float expected = p.move.jumpSpeed * p.move.jumpSpeed / (2.0f * p.move.gravity);
    CHECK_NEAR(peak, expected, 0.1);
    CHECK(s.motion == Motion::Ground);
}

TEST(movement_wallrun_and_walljump) {
    const ArenaMap map = testMap();
    SimParams p;
    PlayerState s = groundedPlayer(map, p, {0, 0, 0});
    uint32_t seq = 100;
    const float yaw = 1.5707963f;  // Blick nach +x, auf die Wand zu (Wand ab x = 3)

    bool wallRan = false;
    stepPlayer(s, cmdOf(++seq, yaw, BtnJump, 127), map.world, p, nullptr);
    for (int i = 0; i < 40 && !wallRan; ++i) {
        stepPlayer(s, cmdOf(++seq, yaw, 0, 127), map.world, p, nullptr);
        wallRan = s.motion == Motion::WallRun;
    }
    CHECK(wallRan);
    CHECK_NEAR(s.wallNormal.x, -1.0, 1e-4);

    // Eine Weile an der Wand laufen: Hoehe halten (kaum Fallen) und seitlich vorankommen
    const float z0 = s.pos.z;
    const float y0 = s.pos.y;
    for (int i = 0; i < 20; ++i) stepPlayer(s, cmdOf(++seq, yaw, 0, 127), map.world, p, nullptr);
    CHECK(s.motion == Motion::WallRun);
    CHECK(std::fabs(s.pos.z - z0) > 1.5f);
    CHECK(s.pos.y > y0 - 0.8f);

    // Wandsprung: weg von der Wand und nach oben
    stepPlayer(s, cmdOf(++seq, yaw, BtnJump, 127), map.world, p, nullptr);
    CHECK(s.motion == Motion::Air);
    CHECK(s.vel.x < -3.0f);
    CHECK(s.vel.y > 5.0f);
    CHECK(s.wallJumpLock > 0.0f);

    // Wandlauf-Zeit ist begrenzt: ohne Landen kein endloser Wandlauf
    PlayerState t = groundedPlayer(map, p, {0, 0, 0});
    stepPlayer(t, cmdOf(++seq, yaw, BtnJump, 127), map.world, p, nullptr);
    int wallTicks = 0;
    for (int i = 0; i < 400; ++i) {
        stepPlayer(t, cmdOf(++seq, yaw, 0, 127), map.world, p, nullptr);
        if (t.motion == Motion::WallRun) ++wallTicks;
    }
    CHECK(wallTicks > 20);
    CHECK(wallTicks < static_cast<int>((p.move.wallRunMax + 0.3f) * kTickRate));
}

TEST(movement_dash) {
    const ArenaMap map = testMap();
    SimParams p;
    PlayerState s = groundedPlayer(map, p);
    uint32_t seq = 200;
    const float z0 = s.pos.z;

    stepPlayer(s, cmdOf(++seq, 0, BtnDash, 127), map.world, p, nullptr);
    CHECK(s.motion == Motion::Dash);
    int dashTicks = 1;
    while (s.motion == Motion::Dash && dashTicks < 60) {
        stepPlayer(s, cmdOf(++seq, 0, 0, 127), map.world, p, nullptr);
        ++dashTicks;
    }
    CHECK(dashTicks >= static_cast<int>(p.move.dashTime * kTickRate) - 1);
    CHECK(dashTicks <= static_cast<int>(p.move.dashTime * kTickRate) + 2);
    const float dist = z0 - s.pos.z;
    CHECK(dist > 3.0f && dist < 4.6f);
    CHECK(s.dashCooldown > 0.0f);

    // Cooldown: sofort nochmal geht nicht
    stepPlayer(s, cmdOf(++seq, 0, 0, 127), map.world, p, nullptr);
    stepPlayer(s, cmdOf(++seq, 0, BtnDash, 127), map.world, p, nullptr);
    CHECK(s.motion != Motion::Dash);
}

// ---- Kampf -----------------------------------------------------------------------------------------
struct Duel {
    Match match;
    int a = -1, b = -1;
    uint32_t seqA = 0, seqB = 0;

    Duel(const ArenaMap& map, const SimParams& p) : match(map, p) {
        a = match.addPlayer("A", false);
        b = match.addPlayer("B", false);
        place(a, {0, 0, 0}, 0.0f);
        place(b, {0, 0, -1.2f}, 0.0f);
    }
    void place(int id, glm::vec3 pos, float yaw) {
        PlayerState& s = match.state(id);
        s.pos = pos + glm::vec3(0, 0.001f, 0);
        s.vel = glm::vec3(0);
        s.yaw = yaw;
        s.motion = Motion::Ground;
        s.attackTime = s.attackCooldown = s.comboWindow = s.fireCooldown = 0.0f;
        s.meleeHitIn = -1.0f;
    }
    void step(const InputCmd& inA, int ticks = 1) {
        for (int i = 0; i < ticks; ++i) {
            InputCmd c = inA;
            c.seq = ++seqA;
            match.pushInput(a, c);
            match.tick();
        }
    }
};

TEST(combat_melee_combo) {
    const ArenaMap map = testMap();
    SimParams p;
    Duel d(map, p);

    // Schlag 1
    d.step(cmdOf(0, 0, BtnMelee));
    d.step(cmdOf(0, 0, 0), 15);
    CHECK_NEAR(d.match.state(d.b).health, 100 - p.combat.meleeDamage[0], 1e-4);
    CHECK(d.match.state(d.a).combo == 0);

    // Kombo: Schlag 2 und 3 innerhalb des Zeitfensters
    d.place(d.b, {0, 0, -1.2f}, 0.0f);
    d.step(cmdOf(0, 0, 0), 4);  // Abklingzeit
    d.step(cmdOf(0, 0, BtnMelee));
    d.step(cmdOf(0, 0, 0), 15);
    CHECK(d.match.state(d.a).combo == 1);
    CHECK_NEAR(d.match.state(d.b).health, 100 - p.combat.meleeDamage[0] - p.combat.meleeDamage[1], 1e-4);

    d.place(d.b, {0, 0, -1.2f}, 0.0f);
    d.step(cmdOf(0, 0, 0), 4);
    d.step(cmdOf(0, 0, BtnMelee));
    d.step(cmdOf(0, 0, 0), 15);
    CHECK(d.match.state(d.a).combo == 2);
    CHECK_NEAR(d.match.state(d.b).health,
               100 - p.combat.meleeDamage[0] - p.combat.meleeDamage[1] - p.combat.meleeDamage[2], 1e-4);

    // Nach langer Pause beginnt die Kombo wieder bei 0
    d.place(d.b, {0, 0, -1.2f}, 0.0f);
    d.step(cmdOf(0, 0, 0), 120);
    d.step(cmdOf(0, 0, BtnMelee));
    CHECK(d.match.state(d.a).combo == 0);
}

TEST(combat_melee_range_and_direction) {
    const ArenaMap map = testMap();
    SimParams p;
    Duel d(map, p);

    // Zu weit weg
    d.place(d.b, {0, 0, -6.0f}, 0.0f);
    d.step(cmdOf(0, 0, BtnMelee));
    d.step(cmdOf(0, 0, 0), 15);
    CHECK_NEAR(d.match.state(d.b).health, 100, 1e-6);

    // Hinter dem Angreifer
    d.step(cmdOf(0, 0, 0), 30);
    d.place(d.b, {0, 0, 1.2f}, 0.0f);
    d.step(cmdOf(0, 0, BtnMelee));
    d.step(cmdOf(0, 0, 0), 15);
    CHECK_NEAR(d.match.state(d.b).health, 100, 1e-6);

    // Dash bricht den Schlag ab (Slash-Cancel): kein Treffer
    d.step(cmdOf(0, 0, 0), 60);
    d.place(d.a, {0, 0, 0}, 0.0f);
    d.place(d.b, {0, 0, -1.2f}, 0.0f);
    d.step(cmdOf(0, 0, BtnMelee));
    d.step(cmdOf(0, 0, BtnDash, 0));
    d.step(cmdOf(0, 0, 0), 15);
    CHECK_NEAR(d.match.state(d.b).health, 100, 1e-6);
}

TEST(combat_gun_and_walls) {
    const ArenaMap map = testMap();
    SimParams p;
    Duel d(map, p);

    d.place(d.b, {0, 0, -10.0f}, 0.0f);
    d.step(cmdOf(0, 0, BtnShoot));
    CHECK_NEAR(d.match.state(d.b).health, 100 - p.combat.gunDamage, 1e-4);
    auto shots = d.match.takeShots();
    CHECK(shots.size() == 1);
    if (!shots.empty()) {
        CHECK(shots[0].hit == d.b);
        CHECK_NEAR(shots[0].to.z, -10.0 + 0.35, 0.05);
    }

    // Dauerfeuer: 1 Sekunde = ca. 6 Schuesse (die erste Schuss-Flanke zaehlt schon)
    d.step(cmdOf(0, 0, BtnShoot), 60);
    CHECK(d.match.state(d.b).health < 100 - 4 * p.combat.gunDamage);

    // Wand dazwischen (Wand bei x = 3..4): kein Schaden
    Duel e(map, p);
    e.place(e.a, {6, 0, 0}, -1.5707963f);  // Blick nach -x
    e.place(e.b, {0, 0, 0}, 0.0f);
    e.step(cmdOf(0, -1.5707963f, BtnShoot), 30);
    CHECK_NEAR(e.match.state(e.b).health, 100, 1e-6);
}

TEST(combat_death_and_respawn) {
    const ArenaMap map = testMap();
    SimParams p;
    Duel d(map, p);
    d.place(d.b, {0, 0, -5.0f}, 0.0f);
    d.match.state(d.b).health = 5.0f;

    d.step(cmdOf(0, 0, BtnShoot));
    CHECK(!d.match.state(d.b).alive());
    CHECK(d.match.state(d.b).deaths == 1);
    CHECK(d.match.state(d.a).kills == 1);

    // Tote nehmen keinen Schaden mehr und zaehlen nicht doppelt
    d.step(cmdOf(0, 0, BtnShoot), 30);
    CHECK(d.match.state(d.b).deaths == 1);
    CHECK(d.match.state(d.a).kills == 1);

    d.step(cmdOf(0, 0, 0), static_cast<int>(p.combat.respawnTime * kTickRate) + 5);
    CHECK(d.match.state(d.b).alive());
    CHECK_NEAR(d.match.state(d.b).health, p.combat.maxHealth, 1e-6);
    CHECK(d.match.state(d.b).deaths == 1);  // Zaehler bleiben
}

TEST(bots_play_without_breaking) {
    const ArenaMap map = testMap();
    SimParams p;
    Match m(map, p);
    for (int i = 0; i < 4; ++i) CHECK(m.addPlayer("Bot", true) >= 0);

    for (int t = 0; t < 60 * 60; ++t) {
        m.tick();
        if (t % 300 == 0)
            for (int id : m.playerIds()) {
                const PlayerState& s = m.state(id);
                CHECK(finite3(s.pos) && finite3(s.vel));
                CHECK(s.pos.y > -5.0f && std::fabs(s.pos.x) < 120.0f && std::fabs(s.pos.z) < 120.0f);
            }
    }
    int kills = 0, deaths = 0;
    for (int id : m.playerIds()) {
        kills += m.state(id).kills;
        deaths += m.state(id).deaths;
    }
    std::printf("    Bots nach 60 s: %d Kills, %d Tode\n", kills, deaths);
    CHECK(kills > 0);
    CHECK(kills == deaths);
}

// ---- Netcode ---------------------------------------------------------------------------------------
struct NetFixture {
    ArenaMap map = testMap();
    SimParams params;
    Match match;
    LoopbackHub hub;
    HostSession host;

    NetFixture() : match(map, params), host(hub, match) {}
};

TEST(net_loopback_prediction) {
    NetFixture f;
    f.match.addPlayer("Bot", true);

    auto transport = f.hub.connect();
    ClientSession client(
        *transport, [&](const std::string&) { return &f.map; }, f.params, "Tester");

    float maxCorrection = 0.0f;
    uint32_t seq = 0;
    for (int tick = 0; tick < 60 * 6; ++tick) {
        f.host.update(kDt);
        client.update();
        client.advanceClock(kDt);
        if (client.joined()) {
            // erst stehen, dann im Kreis laufen und springen
            const float yaw = tick * 0.02f;
            uint8_t buttons = (tick % 90 == 0) ? BtnJump : 0;
            client.sendInput(cmdOf(++seq, yaw, buttons, tick > 60 ? 127 : 0));
            maxCorrection = std::max(maxCorrection, glm::length(client.correction()));
        }
    }
    CHECK(client.joined());
    CHECK(!client.failed());
    CHECK(client.myId() >= 0);
    CHECK(f.host.humanCount() == 1);

    const PlayerState& hostState = f.match.state(client.myId());
    const PlayerState& local = client.local();
    CHECK(finite3(local.pos));
    // Host liegt hoechstens ein paar Ticks hinter der Vorhersage
    CHECK(glm::length(local.pos - hostState.pos) < 2.0f);
    CHECK(maxCorrection < 0.5f);

    std::vector<ClientSession::RemotePlayer> remotes;
    client.remotes(remotes);
    CHECK(remotes.size() == 1);
    CHECK(client.infos().size() == 2);  // Bot + ich
    bool sawBot = false;
    for (const auto& kv : client.infos()) sawBot = sawBot || kv.second.bot;
    CHECK(sawBot);
}

TEST(net_hostile_packets) {
    NetFixture f;
    auto transport = f.hub.connect();
    ClientSession client(
        *transport, [&](const std::string&) { return &f.map; }, f.params, "Tester");
    uint32_t seq = 0;
    for (int tick = 0; tick < 120; ++tick) {
        f.host.update(kDt);
        client.update();
        client.advanceClock(kDt);
        if (client.joined()) client.sendInput(cmdOf(++seq, 0.1f * static_cast<float>(tick), 0, 127));
    }
    CHECK(client.joined());
    const int id = client.myId();
    CHECK(id >= 0);

    // NaN/Inf-Winkel duerfen den Zustand nicht vergiften
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    for (int i = 0; i < 30; ++i) {
        client.sendInput(cmdOf(++seq, nan, 0, 127));
        client.sendInput(cmdOf(++seq, 0.0f, 0, 127, 0, inf));
        f.host.update(kDt);
    }
    CHECK(finite3(f.match.state(id).pos));
    CHECK(finite3(f.match.state(id).vel));
    CHECK(std::isfinite(f.match.state(id).yaw) && std::isfinite(f.match.state(id).pitch));

    // Zu grosse Pakete und Flut: kein Absturz, Zustand bleibt gueltig
    std::vector<uint8_t> big(5000, 2);  // Typ 2 = irgendwas
    big[0] = arena::proto::Input;
    for (int i = 0; i < 400; ++i) transport->send(big, false);
    std::vector<uint8_t> small(8, 0);
    small[0] = arena::proto::Input;
    for (int i = 0; i < 5000; ++i) transport->send(small, false);
    f.host.update(kDt);
    CHECK(finite3(f.match.state(id).pos));
    CHECK(f.host.humanCount() == 1);
}

// Namen aus dem Netz: keine Steuerzeichen, hoechstens 24 Bytes
TEST(net_name_is_cleaned) {
    NetFixture f;
    auto transport = f.hub.connect();
    ByteWriter w;
    w.u8(arena::proto::Hello);
    w.u16(arena::proto::kVersion);
    w.str(std::string("A\nB\x1b[31m") + std::string(60, 'x'));
    transport->send(w.data, true);
    f.host.update(kDt);
    CHECK(f.host.humanCount() == 1);
    const std::string name = f.match.name(f.match.playerIds().back());
    CHECK(name.size() <= 24);
    for (unsigned char ch : name) CHECK(ch >= 0x20 && ch != 0x7F);
}

TEST(net_two_clients_see_each_other) {
    NetFixture f;
    auto ta = f.hub.connect();
    auto tb = f.hub.connect();
    ClientSession a(*ta, [&](const std::string&) { return &f.map; }, f.params, "Anna");
    ClientSession b(*tb, [&](const std::string&) { return &f.map; }, f.params, "Ben");

    uint32_t sa = 0, sb = 0;
    for (int tick = 0; tick < 60 * 4; ++tick) {
        f.host.update(kDt);
        a.update();
        b.update();
        a.advanceClock(kDt);
        b.advanceClock(kDt);
        if (a.joined()) a.sendInput(cmdOf(++sa, 0, 0, tick > 30 ? 127 : 0));
        if (b.joined()) b.sendInput(cmdOf(++sb, 0, 0, 0));
    }
    CHECK(a.joined() && b.joined());
    CHECK(a.myId() != b.myId());

    std::vector<ClientSession::RemotePlayer> seenByB;
    b.remotes(seenByB);
    CHECK(seenByB.size() == 1);
    if (!seenByB.empty()) {
        CHECK(seenByB[0].id == a.myId());
        // Anna ist gelaufen (nach -z), Ben sieht sie ungefaehr dort, wo der Host sie hat (Interpolation hinkt etwas)
        CHECK(glm::length(seenByB[0].state.pos - f.match.state(a.myId()).pos) < 3.5f);
    }
    CHECK(b.infos().count(a.myId()) == 1);
    if (b.infos().count(a.myId())) CHECK(b.infos().at(a.myId()).name == "Anna");

    // Anna geht: Ben bekommt PlayerLeft, Match raeumt auf
    ta.reset();
    for (int tick = 0; tick < 30; ++tick) {
        f.host.update(kDt);
        b.update();
    }
    CHECK(f.host.humanCount() == 1);
    CHECK(f.match.playerCount() == 1);
    CHECK(b.infos().count(a.myId()) == 0);
}

TEST(net_map_missing_is_reported) {
    NetFixture f;
    auto t = f.hub.connect();
    ClientSession c(*t, [](const std::string&) -> const ArenaMap* { return nullptr; }, f.params, "X");
    for (int i = 0; i < 30; ++i) {
        f.host.update(kDt);
        c.update();
    }
    CHECK(c.failed());
    CHECK(!c.joined());
}

TEST(net_enet_udp_roundtrip) {
    ArenaMap map = testMap();
    SimParams params;
    Match match(map, params);
    match.addPlayer("Bot", true);

    std::string err;
    auto server = createEnetServer(27777, 8, err);
    if (!server) {
        std::printf("    SKIP: UDP-Server nicht startbar (%s)\n", err.c_str());
        g_skipped = true;
        return;
    }
    HostSession host(*server, match);
    auto transport = createEnetClient("127.0.0.1", 27777, err);
    CHECK(transport != nullptr);
    if (!transport) return;
    ClientSession client(*transport, [&](const std::string&) { return &map; }, params, "UdpTester");

    using Clock = std::chrono::steady_clock;
    auto prev = Clock::now();
    double acc = 0;
    uint32_t seq = 0;
    const auto start = prev;
    bool done = false;
    while (!done && Clock::now() - start < std::chrono::seconds(6)) {
        const auto now = Clock::now();
        const double dt = std::chrono::duration<double>(now - prev).count();
        prev = now;
        host.update(dt);
        client.update();
        client.advanceClock(dt);
        acc += dt;
        while (acc >= kDt) {
            acc -= kDt;
            if (client.joined()) client.sendInput(cmdOf(++seq, 0, 0, 127));
        }
        done = client.joined() && seq > 150;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(client.joined());
    CHECK(client.myId() >= 0);
    if (client.joined()) {
        CHECK(match.has(client.myId()));
        CHECK(glm::length(client.local().pos - match.state(client.myId()).pos) < 3.0f);
        CHECK(client.local().pos.z < -3.0f);  // wirklich gelaufen
    }
    CHECK(host.humanCount() == 1);
}

// ---- Daten aus Dateien ----------------------------------------------------------------------------------
TEST(project_assets) {
    GameData data;
    std::string err;
    if (!data.load(fs::path(g_root), err)) {
        std::printf("    FAIL: %s\n", err.c_str());
        ++g_failures;
        return;
    }
    // Konfigurationen sind angekommen
    CHECK_NEAR(data.params().move.moveSpeed, 6.5, 1e-6);
    CHECK_NEAR(data.params().combat.gunDamage, 12.0, 1e-6);
    CHECK(data.match().getInt("match", "port", 0) == 7777);

    const ArenaMap* map = data.map("maps/arena01.map");
    CHECK(map != nullptr);
    if (!map) return;
    CHECK(map->boxes.size() > 20);
    CHECK(map->spawns.size() >= 8);
    // Niemand spawnt in einer Wand
    const MoveParams mp = data.params().move;
    for (const glm::vec3& sp : map->spawns) {
        const AABB body = AABB::fromCenterHalf(sp + glm::vec3(0, mp.halfExtents.y, 0), mp.halfExtents);
        CHECK(!map->world.overlaps(body));
    }
    // Jede Textur der Karte existiert
    for (const MapBox& b : map->boxes)
        if (!b.texture.empty()) CHECK(data.assets().exists("textures/" + b.texture + ".png"));

    for (const char* f : {"shaders/pbr.vert", "shaders/pbr.frag", "shaders/hud.vert", "shaders/hud.frag", "materials/default.mat",
                          "models/character.glb"})
        CHECK(data.assets().exists(f));
    CHECK(data.map("maps/gibt_es_nicht.map") == nullptr);
}

TEST(gltf_character_and_animation) {
    GameData data;
    std::string err;
    if (!data.load(fs::path(g_root), err)) {
        ++g_failures;
        return;
    }
    ModelData model;
    CHECK(loadGltfFromAssets(data.assets(), "models/character.glb", model, err));
    CHECK(model.meshes.size() == 1);
    CHECK(model.joints.size() == 7);
    CHECK(model.clips.size() == 5);
    for (const char* name : {"idle", "run", "jump", "attack", "death"}) CHECK(model.findClip(name) >= 0);
    CHECK(model.skinned());
    if (model.meshes.empty()) return;

    const MeshData& mesh = model.meshes[0];
    CHECK(mesh.skinned);
    CHECK(mesh.vertices.size() == 8 * 24);
    CHECK(mesh.indices.size() == 8 * 36);
    CHECK(mesh.image == 0);
    CHECK(model.images.size() == 1 && model.images[0].bytes.size() > 8);
    if (!model.images.empty() && model.images[0].bytes.size() > 4) CHECK(model.images[0].bytes[1] == 'P');  // PNG
    for (const ModelVertex& v : mesh.vertices) {
        CHECK(finite3(v.position));
        CHECK(v.joints[0] < 7);
    }

    // Bindepose: global * inverseBind = Einheitsmatrix
    std::vector<glm::mat4> m;
    computeJointMatrices(model, bindPose(model), m);
    CHECK(m.size() == 7);
    for (const glm::mat4& j : m)
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) CHECK_NEAR(j[c][r], c == r ? 1.0 : 0.0, 1e-4);

    // Lauf-Animation bewegt die Beine
    const int run = model.findClip("run");
    Pose pose = bindPose(model);
    sampleClip(model.clips[static_cast<size_t>(run)], 0.0f, pose);
    computeJointMatrices(model, pose, m);
    float moved = 0;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) moved += std::fabs(m[5][c][r] - (c == r ? 1.0f : 0.0f));
    CHECK(moved > 0.1f);

    // Player: Ueberblenden und Weiterlaufen bleibt endlich
    AnimPlayer player(&model);
    player.play(model.findClip("idle"), true);
    for (int i = 0; i < 30; ++i) player.update(1.0f / 60.0f);
    player.play(run, true, 0.2f);
    for (int i = 0; i < 90; ++i) player.update(1.0f / 60.0f, 1.3f);
    CHECK(player.matrices().size() == 7);
    for (const glm::mat4& j : player.matrices()) CHECK(std::isfinite(j[3][0]) && std::isfinite(j[3][1]));

    // Nicht-Schleife bleibt am Ende stehen
    AnimPlayer death(&model);
    death.play(model.findClip("death"), false);
    for (int i = 0; i < 120; ++i) death.update(1.0f / 60.0f);
    CHECK(death.finished());

    // Kaputte Datei: sauberer Fehler
    ModelData bad;
    CHECK(!loadGltfFromAssets(data.assets(), "models/gibt_es_nicht.glb", bad, err));
}

// ---------------------------------------------------------------------------------------------------
int main(int argc, char** argv) {
    g_root = argc > 1 ? argv[1] : fs::current_path().string();
    int run = 0;
    int failedTests = 0;
    for (const TestCase& t : registry()) {
        const int before = g_failures;
        g_skipped = false;
        std::printf("[ RUN  ] %s\n", t.name);
        std::fflush(stdout);
        t.fn();
        ++run;
        const bool failed = g_failures != before;
        failedTests += failed ? 1 : 0;
        std::printf("[ %s ] %s\n", failed ? "FAIL" : (g_skipped ? "SKIP" : " OK "), t.name);
    }
    std::printf("\n%d Tests, %d Pruefungen, %d Fehler\n", run, g_checks, g_failures);
    return failedTests == 0 ? 0 : 1;
}
