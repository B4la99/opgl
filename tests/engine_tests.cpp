// Engine-Tests ohne Fenster und ohne OpenGL. Aufruf: engine_tests [projektordner]
#include "mini.h"

#include "audio/Audio.h"
#include "audio/Mixer.h"
#include "core/Config.h"
#include "core/Particles.h"
#include "resources/AssetFiles.h"
#include "resources/Material.h"
#include "resources/ShaderSource.h"
#include "core/Console.h"
#include "resources/AnimStateMachine.h"
#include "core/FileWatcher.h"
#include "resources/SceneData.h"
#include "window/Actions.h"
#include "resources/SceneText.h"
#include "resources/Shapes.h"
#include "core/Math.h"

#ifdef ENGINE_HAS_PHYSICS3D
#include "physics3d/Physics3D.h"
#endif

#include "Dome.h"

#include <chrono>
#include <filesystem>
#include <map>
#include <fstream>

static std::string g_root;

static AssetFiles projectAssets() {
    AssetFiles a;
    a.mount(std::filesystem::path(g_root) / "assets" / "base");
    return a;
}

static std::shared_ptr<SoundData> constantSound(float value, size_t frames) {
    auto s = std::make_shared<SoundData>();
    s->samples.assign(frames * 2, value);
    return s;
}

// ---- Audio ----------------------------------------------------------------------------------------------
TEST(mixer_basic) {
    Mixer m;
    std::vector<float> out(200);
    m.render(out.data(), 100);
    CHECK(out[0] == 0.0f && out[199] == 0.0f);  // ohne Stimmen: Stille

    const int h = m.play(constantSound(0.5f, 150), {});
    CHECK(h > 0 && m.playing(h));
    m.render(out.data(), 100);
    CHECK_NEAR(out[0], 0.5, 1e-5);
    CHECK_NEAR(out[199], 0.5, 1e-5);
    m.render(out.data(), 100);  // nur noch 50 Frames Rest
    CHECK_NEAR(out[2 * 49], 0.5, 1e-5);
    CHECK_NEAR(out[2 * 60], 0.0, 1e-9);
    CHECK(!m.playing(h));  // aufgeraeumt

    // Lautstaerke und Bus
    VoiceParams p;
    p.volume = 0.5f;
    m.busVolume[0] = 0.5f;
    m.master = 0.5f;
    m.play(constantSound(1.0f, 100), p);
    m.render(out.data(), 100);
    CHECK_NEAR(out[100], 0.125, 1e-4);

    // Uebersteuern wird begrenzt
    m.master = 1.0f;
    m.busVolume[0] = 1.0f;
    for (int i = 0; i < 5; ++i) m.play(constantSound(0.9f, 100), {});
    m.render(out.data(), 100);
    CHECK(out[0] <= 1.0f);

    CHECK(m.play(nullptr, {}) == 0);
}

TEST(mixer_loop_stop_pitch) {
    Mixer m;
    VoiceParams loop;
    loop.loop = true;
    const int h = m.play(constantSound(0.25f, 10), loop);
    std::vector<float> out(2000);
    m.render(out.data(), 1000);
    CHECK(m.playing(h));
    CHECK_NEAR(out[1998], 0.25, 1e-5);  // laeuft weiter ueber das Ende hinaus
    m.stop(h);
    CHECK(!m.playing(h));

    // Pitch 2 = doppelt so schnell zu Ende
    VoiceParams fast;
    fast.pitch = 2.0f;
    const int g = m.play(constantSound(0.5f, 100), fast);
    m.render(out.data(), 40);
    CHECK(m.playing(g));
    m.render(out.data(), 20);
    CHECK(!m.playing(g));

    // Musik-Bus getrennt stoppen
    VoiceParams mus;
    mus.bus = 1;
    mus.loop = true;
    const int a = m.play(constantSound(0.1f, 10), mus);
    const int b = m.play(constantSound(0.1f, 10000), {});
    m.stopBus(1);
    CHECK(!m.playing(a) && m.playing(b));
}

TEST(mixer_spatial) {
    Mixer m;
    m.setListener({0, 0, 0}, {0, 0, -1}, {0, 1, 0});  // Blick nach -z, rechts = +x
    std::vector<float> out(200);

    VoiceParams p;
    p.spatial = true;
    p.position = {10, 0, 0};  // rechts
    m.play(constantSound(1.0f, 1000), p);
    m.render(out.data(), 100);
    m.render(out.data(), 100);  // Verstaerkung ist eingeschwungen
    CHECK(out[198] < 0.05f);           // links fast still
    CHECK(out[199] > out[198] + 0.1f); // rechts lauter

    m.stopAll();
    p.position = {-10, 0, 0};  // links
    m.play(constantSound(1.0f, 1000), p);
    m.render(out.data(), 100);
    m.render(out.data(), 100);
    CHECK(out[198] > out[199] + 0.1f);

    // Weiter weg = leiser, ausserhalb der Reichweite stumm
    m.stopAll();
    p.position = {0, 0, -5};
    m.play(constantSound(1.0f, 1000), p);
    m.render(out.data(), 100);
    m.render(out.data(), 100);
    const float nearGain = out[198];
    m.stopAll();
    p.position = {0, 0, -20};
    m.play(constantSound(1.0f, 1000), p);
    m.render(out.data(), 100);
    m.render(out.data(), 100);
    CHECK(out[198] < nearGain);
    m.stopAll();
    p.position = {0, 0, -100};
    m.play(constantSound(1.0f, 1000), p);
    m.render(out.data(), 100);
    m.render(out.data(), 100);
    CHECK_NEAR(out[198], 0.0, 1e-6);
}

TEST(audio_decode_wav_and_ogg) {
    const AssetFiles assets = projectAssets();
    std::string err;
    auto wav = Audio::decode(assets, "shot", err);
    CHECK(wav != nullptr);
    if (wav) {
        // 0,25 s bei 48 kHz
        CHECK(wav->frames() > 11500 && wav->frames() < 12500);
        float peak = 0;
        for (float s : wav->samples) peak = std::max(peak, std::fabs(s));
        CHECK(peak > 0.05f && peak <= 1.0f);
    }
    auto ogg = Audio::decode(assets, "music", err);
    CHECK(ogg != nullptr);
    if (ogg) {
        CHECK(ogg->frames() > 48000 * 7 && ogg->frames() < 48000 * 9);
        float peak = 0;
        for (float s : ogg->samples) peak = std::max(peak, std::fabs(s));
        CHECK(peak > 0.05f);
    }
    CHECK(Audio::decode(assets, "gibt_es_nicht", err) == nullptr);
    CHECK(!err.empty());
}

// ---- Material -------------------------------------------------------------------------------------------
TEST(material_parse) {
    Material m;
    std::string err;
    const char* text =
        "[material]\nshader = toon\ncull = none\nblend = alpha\ncolor = 1, 0.5, 0.25, 0.5\nmetallic = 0.7\nunbekannt = 1\n"
        "[textures]\nalbedo = crate\nnoise = rauschen\n[params]\nsteps = 3\ntint = 1, 2, 3\nkaputt = abc\n";
    CHECK(Material::parse(text, m, err));
    CHECK(m.shader == "toon");
    CHECK(m.cull == Material::Cull::None && m.blend == Material::Blend::Alpha);
    CHECK(!m.depthWrite);  // transparent: standardmaessig keine Tiefe
    CHECK_NEAR(m.color.g, 0.5, 1e-6);
    CHECK_NEAR(m.color.a, 0.5, 1e-6);
    CHECK_NEAR(m.metallic, 0.7, 1e-6);
    CHECK(m.textures.size() == 2 && m.findTexture("noise") && m.findTexture("noise")->texture == "rauschen");
    CHECK(m.params.size() == 2);  // "kaputt" wird uebersprungen
    CHECK(m.params[1].components == 3 && std::fabs(m.params[1].value.z - 3.0f) < 1e-6f);

    Material bad;
    CHECK(!Material::parse("[nichts]\na = 1\n", bad, err));

    // Mitgelieferte Materialien sind alle gueltig
    const AssetFiles assets = projectAssets();
    for (const std::string& f : assets.list("materials", ".mat")) {
        std::string text2;
        Material mat;
        CHECK(assets.readText(f, text2) && Material::parse(text2, mat, err));
    }
}

#ifdef ENGINE_HAS_PHYSICS3D
// ---- Physik (Jolt) --------------------------------------------------------------------------------------
TEST(physics_bodies_fall_and_rest) {
    PhysicsWorld w;
    const auto ground = w.addBox(PhysicsWorld::Type::Static, {0, -0.5f, 0}, {50, 1, 50});
    const auto ball = w.addSphere(PhysicsWorld::Type::Dynamic, {0, 5, 0}, 1.0f);
    const auto box = w.addBox(PhysicsWorld::Type::Dynamic, {3, 2, 0}, {1, 1, 1});
    CHECK(w.valid(ground) && w.valid(ball) && w.valid(box));
    CHECK(w.bodyCount() == 3);

    const float y0 = w.position(ball).y;
    for (int i = 0; i < 30; ++i) w.update(1.0f / 60.0f);
    CHECK(w.position(ball).y < y0 - 0.5f);  // faellt
    CHECK(w.velocity(ball).y < -2.0f);

    for (int i = 0; i < 300; ++i) w.update(1.0f / 60.0f);
    CHECK_NEAR(w.position(ball).y, 0.5, 0.05);   // liegt auf dem Boden (Radius 0,5)
    CHECK_NEAR(w.position(box).y, 0.5, 0.05);
    CHECK(glm::length(w.velocity(ball)) < 0.1f);
    CHECK(w.position(ground).y == -0.5f);        // Statisches bewegt sich nicht

    // transform() hat Position in der letzten Spalte
    CHECK_NEAR(w.transform(box)[3][1], w.position(box).y, 1e-5);

    w.remove(ball);
    CHECK(!w.valid(ball) && w.bodyCount() == 2);
}

TEST(physics_bounce_impulse_userdata) {
    PhysicsWorld w;
    w.addBox(PhysicsWorld::Type::Static, {0, -0.5f, 0}, {50, 1, 50}, {1, 0, 0, 0}, {0.5f, 1.0f});
    PhysicsWorld::Options o;
    o.restitution = 1.0f;
    o.userData = 4242;
    const auto ball = w.addSphere(PhysicsWorld::Type::Dynamic, {0, 3, 0}, 0.5f, o);
    CHECK(w.userData(ball) == 4242);
    float minY = 100, maxAfter = 0;
    bool bounced = false;
    for (int i = 0; i < 240; ++i) {
        w.update(1.0f / 60.0f);
        const float y = w.position(ball).y;
        if (w.velocity(ball).y > 1.0f) bounced = true;
        if (bounced) maxAfter = std::max(maxAfter, y);
        minY = std::min(minY, y);
    }
    CHECK(bounced);
    CHECK(maxAfter > 1.5f);       // prallt wieder hoch
    CHECK(minY > 0.2f);           // geht nie durch den Boden

    // Impuls und Kraft
    PhysicsWorld g({0, 0, 0});
    const auto b = g.addSphere(PhysicsWorld::Type::Dynamic, {0, 0, 0}, 1.0f);
    g.addImpulse(b, {10, 0, 0});
    g.update(1.0f / 60.0f);
    CHECK(g.velocity(b).x > 0.0f);
    const float vx = g.velocity(b).x;
    g.addForce(b, {1000, 0, 0});
    g.update(1.0f / 60.0f);
    CHECK(g.velocity(b).x > vx);
}

TEST(physics_raycast_and_contacts) {
    PhysicsWorld w;
    const auto ground = w.addBox(PhysicsWorld::Type::Static, {0, -0.5f, 0}, {50, 1, 50});
    w.addBox(PhysicsWorld::Type::Static, {5, 1, 0}, {1, 2, 4});

    PhysicsWorld::RayHit hit;
    CHECK(w.raycast({0, 5, 0}, {0, -1, 0}, 100, hit));
    CHECK(hit.body == ground);
    CHECK_NEAR(hit.distance, 5.0, 1e-3);
    CHECK_NEAR(hit.normal.y, 1.0, 1e-3);
    CHECK_NEAR(hit.point.y, 0.0, 1e-3);
    CHECK(w.raycast({0, 1, 0}, {1, 0, 0}, 100, hit));   // seitlich auf die Wand
    CHECK_NEAR(hit.distance, 4.5, 1e-3);
    CHECK_NEAR(hit.normal.x, -1.0, 1e-3);
    CHECK(!w.raycast({0, 1, 0}, {-1, 0, 0}, 20, hit));  // ins Leere
    CHECK(!w.raycast({0, 5, 0}, {0, -1, 0}, 2, hit));   // zu kurz

    // Aufprall meldet einen Kontakt mit Geschwindigkeit
    const auto ball = w.addSphere(PhysicsWorld::Type::Dynamic, {0, 4, 0}, 1.0f);
    float maxSpeed = 0;
    bool sawPair = false;
    for (int i = 0; i < 120; ++i) {
        w.update(1.0f / 60.0f);
        for (const auto& c : w.takeContacts()) {
            maxSpeed = std::max(maxSpeed, c.speed);
            if ((c.a == ball && c.b == ground) || (c.a == ground && c.b == ball)) sawPair = true;
        }
    }
    CHECK(sawPair);
    CHECK(maxSpeed > 4.0f);
    CHECK(w.takeContacts().empty());  // Liste wurde geleert

    // Ausloeser (Sensor): meldet, aber Kugel faellt hindurch
    PhysicsWorld::Options so;
    so.sensor = true;
    PhysicsWorld t;
    const auto trigger = t.addBox(PhysicsWorld::Type::Static, {0, 2, 0}, {4, 1, 4}, {1, 0, 0, 0}, so);
    const auto fall = t.addSphere(PhysicsWorld::Type::Dynamic, {0, 6, 0}, 0.5f);
    bool entered = false;
    for (int i = 0; i < 90; ++i) {
        t.update(1.0f / 60.0f);
        for (const auto& c : t.takeContacts())
            if (c.sensor && (c.a == trigger || c.b == trigger)) entered = true;
    }
    CHECK(entered);
    CHECK(t.position(fall).y < 1.0f);  // ist durchgefallen
}

TEST(physics_character_and_kinematic_and_mesh) {
    PhysicsWorld w;
    w.addBox(PhysicsWorld::Type::Static, {0, -0.5f, 0}, {100, 1, 100});
    w.addBox(PhysicsWorld::Type::Static, {5, 1, 0}, {1, 2, 10});  // Wand bei x = 4,5

    PhysicsCharacter c(w, {0, 3, 0});
    for (int i = 0; i < 90; ++i) c.update(1.0f / 60.0f);
    CHECK(c.onGround());
    CHECK_NEAR(c.position().y, 0.0, 0.05);

    // Laufen: 3 m/s fuer 1 s
    c.setVelocity({3, 0, 0});
    for (int i = 0; i < 60; ++i) c.update(1.0f / 60.0f);
    CHECK_NEAR(c.position().x, 3.0, 0.2);

    // Gegen die Wand: bleibt davor stehen (Kapselradius 0,35)
    for (int i = 0; i < 120; ++i) c.update(1.0f / 60.0f);
    CHECK(c.position().x < 4.5f && c.position().x > 3.9f);

    // Springen: hoch und wieder landen
    c.setVelocity({0, 0, 0});
    c.jump(6.0f);
    float peak = 0;
    for (int i = 0; i < 120; ++i) {
        c.update(1.0f / 60.0f);
        peak = std::max(peak, c.position().y);
    }
    CHECK(peak > 1.2f && peak < 2.2f);   // v^2 / 2g = 1,83 m
    CHECK(c.onGround());
    c.jump(6.0f);                         // in der Luft wirkungslos? hier am Boden: springt
    c.update(1.0f / 60.0f);
    CHECK(c.position().y > 0.0f);

    // Kinematische Plattform traegt keine Eigenbewegung, folgt aber dem Ziel
    PhysicsWorld k;
    const auto plat = k.addBox(PhysicsWorld::Type::Kinematic, {0, 0, 0}, {2, 0.2f, 2});
    for (int i = 0; i < 60; ++i) {
        k.moveKinematic(plat, {static_cast<float>(i) * 0.05f, 0, 0}, {1, 0, 0, 0}, 1.0f / 60.0f);
        k.update(1.0f / 60.0f);
    }
    CHECK(k.position(plat).x > 2.0f);

    // Dreiecksnetz als Boden: ein grosses Dreieck-Paar bei y = 0
    PhysicsWorld m;
    const std::vector<glm::vec3> v = {{-20, 0, -20}, {20, 0, -20}, {20, 0, 20}, {-20, 0, 20}};
    const std::vector<uint32_t> idx = {0, 2, 1, 0, 3, 2};
    CHECK(m.addMesh(v, idx) != PhysicsWorld::kNone);
    const auto s = m.addSphere(PhysicsWorld::Type::Dynamic, {0, 3, 0}, 1.0f);
    for (int i = 0; i < 180; ++i) m.update(1.0f / 60.0f);
    CHECK_NEAR(m.position(s).y, 0.5, 0.1);
}
#endif

// ---- Partikel -------------------------------------------------------------------------------------------
TEST(particles_config_and_sim) {
    ParticleConfig c;
    std::string err;
    CHECK(ParticleConfig::parse("[particles]\nrate = 100\nmax = 50\nlifetime = 0.5, 1\nspeed = 2, 2\ndirection = 0, 2, 0\nspread = 0\n"
                                "gravity = 0, -10, 0\nblend = alpha\nsize = 1, 3\n", c, err));
    CHECK(!c.additive && c.maxParticles == 50);
    CHECK_NEAR(c.direction.y, 1.0, 1e-6);  // normalisiert
    CHECK_NEAR(c.size.y, 3.0, 1e-6);
    CHECK(!ParticleConfig::parse("[x]\n", c, err));

    ParticleSystem sys(c, 5);
    sys.position = {1, 2, 3};
    for (int i = 0; i < 30; ++i) sys.update(1.0f / 60.0f);
    CHECK(sys.particles().size() >= 40 && sys.particles().size() <= 50);  // 100/s * 0.5 s, begrenzt durch max
    float maxY = 0;
    for (const Particle& p : sys.particles()) {
        maxY = std::max(maxY, p.pos.y);
        CHECK_NEAR(p.pos.x, 1.0, 1e-4);        // spread 0: genau senkrecht
        CHECK_NEAR(p.pos.z, 3.0, 1e-4);
    }
    CHECK(maxY > 2.05f);                       // wurde nach oben ausgestossen

    // Auslaufen: ohne Emission verschwinden alle nach der maximalen Lebensdauer
    sys.emitting = false;
    for (int i = 0; i < 70; ++i) sys.update(1.0f / 60.0f);
    CHECK(sys.finished());

    // burst + Schwerkraft: nach oben geworfen, faellt irgendwann
    c.rate = 0;
    c.lifetime = {3, 3};
    c.maxParticles = 1000;
    ParticleSystem b(c, 9);
    b.burst(10);
    CHECK(b.particles().size() == 10);
    for (int i = 0; i < 20; ++i) b.update(1.0f / 60.0f);
    const float yEarly = b.particles()[0].pos.y;
    for (int i = 0; i < 60; ++i) b.update(1.0f / 60.0f);
    CHECK(b.particles()[0].vel.y < 0.0f);          // faellt wieder
    CHECK(b.particles()[0].pos.y != yEarly);

    // gleicher Startwert = gleicher Ablauf
    ParticleSystem x(c, 3), y(c, 3);
    x.burst(5); y.burst(5);
    for (int i = 0; i < 10; ++i) { x.update(0.016f); y.update(0.016f); }
    CHECK(x.particles()[2].pos == y.particles()[2].pos);

    const AssetFiles assets = projectAssets();
    for (const std::string& f : assets.list("particles", ".part")) {
        std::string text;
        ParticleConfig pc;
        CHECK(assets.readText(f, text) && ParticleConfig::parse(text, pc, err));
    }
}

int main(int argc, char** argv) {
    g_root = argc > 1 ? argv[1] : std::filesystem::current_path().string();
    return miniMain();
}

TEST(dome_dig_carry_deposit) {
    dome::Game g(1);
    const int mid = dome::kW / 2;
    // In der Kuppel: nicht ueber die Erde hinaus
    for (int i = 0; i < 200; ++i) g.movePlayer({1, 0}, 0.02f);
    CHECK(g.player.x < dome::kShaft);
    // Graben: Erde im Weg wird nach einer Weile frei
    g.player = {0.0f, -1.5f};
    CHECK(g.cells[2][mid] == dome::Cell::Dirt || g.cells[2][mid] == dome::Cell::Iron || g.cells[2][mid] == dome::Cell::Rock);
    g.cells[2][mid] = dome::Cell::Dirt;
    for (int i = 0; i < 100; ++i) g.movePlayer({0, -1}, 0.02f);
    CHECK(g.cells[2][mid] == dome::Cell::Air);
    CHECK(g.carried.empty());
    // Eisen darunter: einsammeln
    g.player = {0.0f, -2.5f};
    g.cells[3][mid] = dome::Cell::Iron;
    for (int i = 0; i < 200 && g.carried.empty(); ++i) g.movePlayer({0, -1}, 0.02f);
    CHECK(g.carried.size() == 1);
    CHECK(g.cells[3][mid] == dome::Cell::Air);
    // voller Rucksack: Erz bleibt stehen
    g.carried = {dome::Cell::Iron, dome::Cell::Iron};
    g.player = {0.0f, -3.5f};
    g.cells[4][mid] = dome::Cell::Iron;
    for (int i = 0; i < 200; ++i) g.movePlayer({0, -1}, 0.02f);
    CHECK(g.full);
    CHECK(g.cells[4][mid] == dome::Cell::Iron);
    // abliefern
    g.player = {0.0f, 0.3f};
    g.update(0.02f, {0, 5}, false);
    CHECK(g.carried.empty());
    CHECK(g.iron == 2);
}

TEST(dome_waves_and_upgrades) {
    dome::Game g(2);
    g.iron = 100;
    g.gold = 5;
    const int cost = g.cost(dome::Up::Laser);
    CHECK(g.buy(dome::Up::Laser));
    CHECK(g.iron == 100 - cost);
    CHECK(g.laserDps() > 35.0f);
    CHECK(g.buy(dome::Up::Capacity));
    CHECK(g.capacity() == 3);
    g.timer = 0.0f;
    g.update(0.02f, {10, 1}, false);
    CHECK(g.phase == dome::Phase::Defend);
    CHECK(!g.buy(dome::Up::Laser));  // nur in der Mining-Phase
    // Laser auf die Oberflaeche rechts: alle Monster sterben, Welle endet
    int guard = 0;
    while (g.phase == dome::Phase::Defend && guard++ < 20000) {
        glm::vec2 aim = {10.0f, 0.5f};
        for (const auto& m : g.monsters) {
            aim = m.pos;
            break;
        }
        g.update(0.02f, aim, true);
    }
    CHECK(g.phase == dome::Phase::Mine);
    CHECK(g.wave == 2);
    CHECK(g.domeHp > 0.0f);
}

TEST(dome_game_over) {
    dome::Game g(3);
    g.timer = 0.0f;
    g.update(0.02f, {0, 5}, false);
    int guard = 0;
    while (g.phase == dome::Phase::Defend && guard++ < 100000) g.update(0.02f, {0, 20}, false);  // nie schiessen
    CHECK(g.phase == dome::Phase::Over);
    g.reset(9);
    CHECK(g.phase == dome::Phase::Mine);
    CHECK(g.domeHp == g.domeMax());
}

TEST(shapes_geometry) {
    const Shape all[] = {Shape::Cube, Shape::Sphere, Shape::Cylinder, Shape::Cone, Shape::Pyramid,
                         Shape::Capsule, Shape::Torus, Shape::Plane, Shape::Quad, Shape::Triangle};
    for (Shape s : all) {
        const MeshData m = makeShape(s);
        CHECK(!m.vertices.empty());
        CHECK(m.indices.size() % 3 == 0 && !m.indices.empty());
        bool inBox = true, indexOk = true;
        for (const ModelVertex& v : m.vertices)
            for (int k = 0; k < 3; ++k)
                if (std::fabs(v.position[k]) > 0.5001f) inBox = false;
        int wrong = 0;
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            const uint32_t a = m.indices[i], b = m.indices[i + 1], c = m.indices[i + 2];
            if (a >= m.vertices.size() || b >= m.vertices.size() || c >= m.vertices.size()) {
                indexOk = false;
                continue;
            }
            const glm::vec3 n = glm::cross(m.vertices[b].position - m.vertices[a].position, m.vertices[c].position - m.vertices[a].position);
            if (glm::length(n) < 1e-7f) continue;  // entartet (Pol der Kugel)
            const glm::vec3 avg = m.vertices[a].normal + m.vertices[b].normal + m.vertices[c].normal;
            if (glm::dot(glm::normalize(n), avg) <= 0.0f) ++wrong;  // Windung gegen die Normale
        }
        if (!inBox || !indexOk || wrong) std::printf("    Form %s: inBox=%d index=%d falsch gewundene Dreiecke=%d\n", shapeName(s), inBox, indexOk, wrong);
        CHECK(inBox);
        CHECK(indexOk);
        CHECK(wrong == 0);
    }
}

TEST(transform_fluent) {
    const Transform t = Transform::at({1, 2, 3}).yaw(1.0f).size(2.0f);
    const glm::mat4 m = t;
    CHECK(std::fabs(m[3].x - 1.0f) < 1e-5f && std::fabs(m[3].y - 2.0f) < 1e-5f && std::fabs(m[3].z - 3.0f) < 1e-5f);
    CHECK(std::fabs(glm::length(glm::vec3(m[0])) - 2.0f) < 1e-4f);
    const Transform fwd = Transform::at({0, 0, 0}).yaw(0.0f);
    CHECK(std::fabs(fwd.forward().z + 1.0f) < 1e-5f);
    const glm::mat4 child = Transform::at({0, 5, 0}) * Transform::at({1, 0, 0});
    CHECK(std::fabs(child[3].x - 1.0f) < 1e-5f && std::fabs(child[3].y - 5.0f) < 1e-5f);
}

TEST(math_rays_and_decompose) {
    const Mat4 view = math::lookAt({0, 0, 10}, {0, 0, 0});
    const Mat4 proj = math::perspective(60.0f, 2.0f);
    // Bildmitte zeigt auf den Ursprung
    const math::Ray c = math::screenRay(400, 200, 800, 400, view, proj);
    CHECK(std::fabs(c.dir.z + 1.0f) < 1e-4f && std::fabs(c.dir.x) < 1e-4f);
    // Runde: Weltpunkt -> Bildschirm -> Strahl -> Ebene = derselbe Punkt
    const Vec3 p(2.0f, 1.0f, 0.0f);
    const Vec2 s = math::worldToScreen(p, proj * view, 800, 400);
    const auto hit = math::rayPlaneHit(math::screenRay(s.x, s.y, 800, 400, view, proj), {0, 0, 0}, {0, 0, 1});
    CHECK(hit.has_value());
    CHECK(hit && glm::length(*hit - p) < 1e-3f);
    // Kugel/Box
    float t = 0;
    CHECK(math::raySphere(c, {0, 0, 0}, 1.0f, t) && std::fabs(t - 9.0f) < 1e-3f);
    CHECK(!math::raySphere(c, {5, 0, 0}, 1.0f, t));
    CHECK(math::rayBox(c, {-1, -1, -1}, {1, 1, 1}, t) && std::fabs(t - 9.0f) < 1e-3f);
    CHECK(!math::rayBox(c, {3, 3, -1}, {4, 4, 1}, t));
    // compose <-> decompose
    const Vec3 pos(1, 2, 3), eul(0.3f, -0.8f, 0.5f), sc(2, 3, 0.5f);
    const Transform d = math::decompose(math::compose(pos, eul, sc));
    CHECK(glm::length(d.position - pos) < 1e-5f && glm::length(d.scale - sc) < 1e-4f && glm::length(d.rotation - eul) < 1e-4f);
    // facing
    const Vec3 want = glm::normalize(Vec3(1, 0.5f, -2));
    CHECK(glm::length(Transform().facing(want).forward() - want) < 1e-5f);
    CHECK(std::fabs(math::wrapAngle(7.0f) - (7.0f - math::tau)) < 1e-5f);
    CHECK(math::moveTowards(0.0f, 1.0f, 0.25f) == 0.25f);
}

// Shader-Quelltext ohne OpenGL pruefen: #include aufloesen, Kreise/Tiefe erkennen, alle mitgelieferten Shader
TEST(shader_source_expansion) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "opgl_shader_test";
    fs::remove_all(dir);
    fs::create_directories(dir / "assets/base/shaders");
    auto write = [&](const char* name, const char* text) {
        std::ofstream(dir / "assets/base/shaders" / name) << text;
    };
    write("a.frag", "#version 330 core\n#include \"b.glsl\"\nvoid main(){}\n");
    write("b.glsl", "float f(){return 1.0;}\n");
    write("loop1.frag", "#include \"loop2.glsl\"\n");
    write("loop2.glsl", "#include \"loop1.frag\"\n");
    write("missing.frag", "#include \"nope.glsl\"\n");
    write("quote.frag", "#include b.glsl\n");
    AssetFiles assets;
    assets.mount(dir / "assets/base");
    std::string out, err;
    CHECK(expandShaderSource(assets, "shaders/a.frag", out, err));
    CHECK(out.find("float f()") != std::string::npos && out.find("#include") == std::string::npos);
    CHECK(out.rfind("#version", 0) == 0);
    out.clear();
    CHECK(!expandShaderSource(assets, "shaders/loop1.frag", out, err) && !err.empty());
    out.clear();
    CHECK(!expandShaderSource(assets, "shaders/missing.frag", out, err));
    out.clear();
    CHECK(!expandShaderSource(assets, "shaders/quote.frag", out, err));
    fs::remove_all(dir);

    // Alle mitgelieferten Shader: Paare .vert/.frag, beginnen mit #version 330 core, haben main()
    const fs::path shipped = fs::path(g_root) / "assets/base";
    AssetFiles real;
    real.mount(shipped);
    int count = 0;
    for (const auto& e : fs::directory_iterator(shipped / "shaders")) {
        const std::string ext = e.path().extension().string();
        if (ext != ".vert" && ext != ".frag") continue;
        std::string text, error;
        const bool ok = expandShaderSource(real, "shaders/" + e.path().filename().string(), text, error);
        if (!ok) std::printf("    %s: %s\n", e.path().filename().string().c_str(), error.c_str());
        CHECK(ok);
        CHECK(text.rfind("#version 330 core", 0) == 0);
        CHECK(text.find("void main") != std::string::npos);
        const fs::path partner = e.path().parent_path() / (e.path().stem().string() + (ext == ".vert" ? ".frag" : ".vert"));
        CHECK(fs::exists(partner) || e.path().stem() == "fullscreen");  // fullscreen.vert ist nur ein Include fuer Post-Shader
        ++count;
    }
    CHECK(count >= 30);
}

// ---- Szenen: Prefabs, Overrides, Patch, Raster ------------------------------------------------------------
namespace {
SceneReader memReader(const std::map<std::string, std::string>& files) {
    return [&files](const std::string& name, Config& out) {
        auto it = files.find(name);
        if (it == files.end()) return false;
        return mergeSceneLayers({it->second}, out);
    };
}
const SceneNode* nodeAt(const SceneData& d, const std::string& path) {
    for (const SceneNode& n : d.nodes)
        if (n.path == path) return &n;
    return nullptr;
}
}  // namespace

TEST(scene_instance_nesting_and_transform) {
    std::map<std::string, std::string> f;
    f["cube"] = "[box b]\nsize = 2,2,2\npos = 0,1,0\n";
    f["house"] = "[instance left]\nscene = cube\npos = -3,0,0\n[instance right]\nscene = cube\npos = 3,0,0\n";
    f["city"] = "[camera]\npos = 1,2,3\n[instance h]\nscene = house\npos = 10,0,0\nyaw = 90\n";
    SceneData d;
    std::string err;
    CHECK(resolveScene(memReader(f), "city", d, err));
    CHECK(d.nodes.size() == 2);
    CHECK(d.global("camera") != nullptr);
    const SceneNode* l = nodeAt(d, "h/left/b");
    const SceneNode* r = nodeAt(d, "h/right/b");
    CHECK(l && r);
    if (l && r) {
        // yaw 90: lokales -x wird zu +z (Rechtssystem, Drehung um y)
        const glm::vec3 pl = glm::vec3(l->world[3]), pr = glm::vec3(r->world[3]);
        CHECK_NEAR(pl.x, 10.0, 1e-4);
        CHECK_NEAR(pl.y, 1.0, 1e-4);
        CHECK_NEAR(pl.z, 3.0, 1e-4);
        CHECK_NEAR(pr.z, -3.0, 1e-4);
        CHECK_NEAR(glm::length(glm::vec3(l->world[0])), 2.0, 1e-4);  // Groesse bleibt 2
    }
}

TEST(scene_overrides_and_remove) {
    std::map<std::string, std::string> f;
    f["cube"] = "[box b]\ncolor = 1,0,0\n[box c]\ncolor = 0,1,0\n";
    f["house"] = "[instance w]\nscene = cube\nb.color = 0,0,1\nc.remove = true\n";
    f["city"] = "[instance h1]\nscene = house\n[instance h2]\nscene = house\nw/b.color = 9,9,9\nw/c.remove = false\n[instance h3]\nscene = house\nw.pos = 0,5,0\n";
    SceneData d;
    std::string err;
    CHECK(resolveScene(memReader(f), "city", d, err));
    const SceneNode* a = nodeAt(d, "h1/w/b");
    const SceneNode* b = nodeAt(d, "h2/w/b");
    CHECK(a && b);
    if (a) CHECK(a->params.getString("color") == "0,0,1");      // innerer Override aus house
    if (b) CHECK(b->params.getString("color") == "9,9,9");      // aeusserer gewinnt
    CHECK(nodeAt(d, "h1/w/c") == nullptr);                       // remove im house
    CHECK(nodeAt(d, "h2/w/c") != nullptr);                       // aussen wieder eingeschaltet
    const SceneNode* c = nodeAt(d, "h3/w/b");
    CHECK(c && std::abs(c->world[3].y - 5.0f) < 1e-4);            // Instanz selbst per Override verschoben
    f["city"] += "[instance bad]\nscene = house\nnix.color = 1\n";
    CHECK(resolveScene(memReader(f), "city", d, err));
    CHECK(!d.warnings.empty());  // Override ohne Ziel meldet eine Warnung
}

TEST(scene_cycles_and_limits) {
    std::map<std::string, std::string> f;
    f["a"] = "[instance x]\nscene = b\n";
    f["b"] = "[instance y]\nscene = a\n";
    SceneData d;
    std::string err;
    CHECK(!resolveScene(memReader(f), "a", d, err));
    CHECK(err.find("Zyklus") != std::string::npos);
    CHECK(!resolveScene(memReader(f), "nix", d, err));
    f["big"] = "[instance x]\nscene = a\nrepeat = 1000, 1000, 1\n";
    f["a"] = "[box q]\n";
    CHECK(!resolveScene(memReader(f), "big", d, err));
    // Tiefe: Kette s0 -> s1 -> ... -> s12
    std::map<std::string, std::string> chain;
    for (int i = 0; i < 12; ++i) chain["s" + std::to_string(i)] = "[instance n]\nscene = s" + std::to_string(i + 1) + "\n";
    chain["s12"] = "[box z]\n";
    CHECK(!resolveScene(memReader(chain), "s0", d, err));
    CHECK(err.find("tief") != std::string::npos);
    // fehlende Kind-Szene: nur Warnung
    f["w"] = "[instance m]\nscene = gibtsnicht\n[box ok]\n";
    CHECK(resolveScene(memReader(f), "w", d, err));
    CHECK(d.nodes.size() == 1 && d.warnings.size() == 1);
}

TEST(scene_repeat_jitter_seed_pick) {
    std::map<std::string, std::string> f;
    f["cube"] = "[box b]\n";
    f["red"] = "[box b]\ncolor = 1,0,0\n";
    f["row"] = "[instance r]\nscene = cube\nrepeat = 4, 1, 2\nspacing = 2, 0, 3\njitter = 0.5, 0, 0.5\nseed = 5\n";
    SceneData d1, d2;
    std::string err;
    CHECK(resolveScene(memReader(f), "row", d1, err) && resolveScene(memReader(f), "row", d2, err));
    CHECK(d1.nodes.size() == 8);
    bool same = d1.nodes.size() == d2.nodes.size();
    for (size_t i = 0; same && i < d1.nodes.size(); ++i) same = d1.nodes[i].world == d2.nodes[i].world;
    CHECK(same);  // reproduzierbar
    // ohne jitter: exaktes Raster, mit jitter im Rahmen
    for (size_t i = 0; i < d1.nodes.size(); ++i) {
        const int ix = static_cast<int>(i) % 4, iz = static_cast<int>(i) / 4;
        CHECK(std::abs(d1.nodes[i].world[3].x - 2.0f * ix) <= 0.5f + 1e-4f);
        CHECK(std::abs(d1.nodes[i].world[3].z - 3.0f * iz) <= 0.5f + 1e-4f);
    }
    f["mix"] = "[instance m]\nscene = cube, red\nrepeat = 40\nspacing = 1, 0, 0\n";
    SceneData d3;
    CHECK(resolveScene(memReader(f), "mix", d3, err));
    int reds = 0;
    for (const SceneNode& n : d3.nodes) reds += n.params.has("color") ? 1 : 0;
    CHECK(reds > 5 && reds < 35);  // beide Varianten kommen vor
    f["seed2"] = "[instance r]\nscene = cube\nrepeat = 4, 1, 2\nspacing = 2, 0, 3\njitter = 0.5, 0, 0.5\nseed = 6\n";
    SceneData d4;
    CHECK(resolveScene(memReader(f), "seed2", d4, err));
    CHECK(!(d4.nodes[1].world == d1.nodes[1].world));  // anderer seed -> andere Streuung
}

TEST(scene_patch_layers) {
    const std::string base = "[box wand]\ncolor = 1,0,0\nsize = 1,2,3\n[box tuer]\ncolor = 0,0,1\n[light l]\nintensity = 5\n";
    const std::string patch = "[scene]\nmode = patch\n[box wand]\ncolor = 0,1,0\n[box tuer]\nremove = true\n[box neu]\nsize = 9\n";
    Config c;
    CHECK(mergeSceneLayers({base, patch}, c));
    CHECK(c.getString("box wand", "color", "") == "0,1,0");   // ersetzt
    CHECK(c.getString("box wand", "size", "") == "1,2,3");    // bleibt
    CHECK(c.find("box tuer") == nullptr);                      // entfernt
    CHECK(c.find("box neu") != nullptr && c.find("light l") != nullptr);
    CHECK(c.find("scene") == nullptr);
    // ohne mode = patch ersetzt die Datei komplett
    CHECK(mergeSceneLayers({base, "[box x]\n"}, c));
    CHECK(c.find("box wand") == nullptr && c.find("box x") != nullptr);
    CHECK(!mergeSceneLayers({}, c));
}

TEST(scene_bake_roundtrip_and_shipped) {
    AssetFiles assets = projectAssets();
    SceneData d;
    std::string err;
    CHECK(resolveScene(sceneReaderFor(assets), "stadt", d, err));
    CHECK(err.empty());
    CHECK(d.warnings.empty());
    CHECK(d.nodes.size() > 60);  // 12 Haeuser * (4 Waende + Tuer + Dach + Licht) + Rathaus + Boden
    // Backen und wieder laden: gleiche Knoten, gleiche Matrizen
    const std::string baked = sceneToText(d);
    std::map<std::string, std::string> f;
    f["baked"] = baked;
    SceneData d2;
    CHECK(resolveScene(memReader(f), "baked", d2, err));
    CHECK(d2.nodes.size() == d.nodes.size());
    bool ok = d2.nodes.size() == d.nodes.size();
    for (size_t i = 0; ok && i < d.nodes.size(); ++i) {
        if (d.nodes[i].type == "light") continue;
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) ok = ok && std::abs(d.nodes[i].world[c][r] - d2.nodes[i].world[c][r]) < 1e-3f;
    }
    CHECK(ok);
    // alle ausgelieferten Szenen lassen sich aufloesen
    for (const std::string& file : assets.list("scenes", ".scene")) {
        std::string name = file.substr(file.rfind('/') + 1);
        name = name.substr(0, name.size() - 6);
        SceneData sd;
        CHECK(resolveScene(sceneReaderFor(assets), name, sd, err));
    }
}

TEST(scenetext_line_patching) {
    std::string t = "; Kopf\r\n[box a]\r\npos = 1,2,3 ; wichtig\r\nsize = 1\r\n; ende a\r\n\r\n[box b]\r\ncolor = 1,0,0";
    CHECK(scenetext::hasSection(t, "box b") && !scenetext::hasSection(t, "box c"));
    CHECK(scenetext::setKey(t, "box a", "pos", "9, 9, 9"));
    CHECK(t.find("pos = 9, 9, 9 ; wichtig\r\n") != std::string::npos);  // Kommentar + CRLF bleiben
    CHECK(scenetext::setKey(t, "box a", "yaw", "45"));
    CHECK(t.find("size = 1\r\nyaw = 45\r\n; ende a") != std::string::npos);  // vor dem Schlusskommentar eingefuegt
    CHECK(scenetext::setKey(t, "box b", "uv", "2"));
    CHECK(!scenetext::setKey(t, "box zz", "x", "1"));
    CHECK(scenetext::removeKey(t, "box a", "yaw") && t.find("yaw") == std::string::npos);
    scenetext::appendSection(t, "box neu", {{"pos", "0,0,0"}});
    Config c;
    c.parse(t);
    CHECK(c.find("box neu") != nullptr);
    CHECK(c.getString("box a", "pos", "") == "9, 9, 9");
    CHECK(c.getString("box b", "uv", "") == "2");
    CHECK(scenetext::sectionNames(t).size() == 3);
    // Roundtrip ohne Aenderung bleibt byte-gleich
    std::string u = "[a]\nx = 1\n\n[b]\ny = 2\n";
    std::string v = u;
    scenetext::setKey(v, "a", "x", "1");
    CHECK(v == u);
}

TEST(scenetext_override_roundtrip_with_resolver) {
    // Was der Editor schreibt (Override an der Instanz), muss der Resolver wieder lesen
    std::string root = "[instance v]\nscene = house\nrepeat = 2\nspacing = 5,0,0\n";
    std::map<std::string, std::string> f;
    f["cube"] = "[box b]\ncolor = 1,1,1\n";
    f["house"] = "[instance w]\nscene = cube\n";
    CHECK(scenetext::setKey(root, "instance v", "w/b.color", "1, 0, 0"));
    CHECK(scenetext::setKey(root, "instance v", "w/b.color", "0, 1, 0"));  // zweites Setzen ersetzt
    f["root"] = root;
    SceneData d;
    std::string err;
    CHECK(resolveScene(memReader(f), "root", d, err));
    CHECK(d.nodes.size() == 2);
    for (const SceneNode& n : d.nodes) CHECK(n.params.getString("color") == "0, 1, 0");
    CHECK(d.warnings.empty());
}

TEST(frustum_culling_math) {
    const Mat4 view = math::lookAt({0, 0, 0}, {0, 0, -1});
    const Mat4 proj = math::perspective(60.0f, 1.0f, 0.1f, 100.0f);
    const math::Frustum f = math::Frustum::fromViewProj(proj * view);
    CHECK(f.sphereVisible({0, 0, -10}, 0.5f));
    CHECK(!f.sphereVisible({0, 0, 10}, 0.5f));      // hinter der Kamera
    CHECK(!f.sphereVisible({0, 0, -200}, 0.5f));    // hinter der Fernebene
    CHECK(!f.sphereVisible({50, 0, -10}, 1.0f));    // weit rechts
    CHECK(f.sphereVisible({6.3f, 0, -10}, 1.0f));   // Kante: Mitte knapp draussen, Kugel ragt hinein (tan30*10 = 5.77)
    CHECK(f.boxVisible({-1, -1, -11}, {1, 1, -9}));
    CHECK(!f.boxVisible({20, -1, -11}, {22, 1, -9}));
    CHECK(f.boxVisible({-100, -100, -50}, {100, 100, -5}));  // grosse Box umschliesst die Sicht
}

TEST(file_watcher_detects_changes) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "opgl_watch_test";
    fs::remove_all(dir);
    fs::create_directories(dir / "sub");
    FileWatcher w;
    w.add(dir);
    CHECK(!w.poll());  // Grundzustand
    CHECK(!w.poll());  // nichts passiert
    std::ofstream(dir / "sub" / "a.txt") << "eins";
    CHECK(w.poll());   // neue Datei
    CHECK(!w.poll());
    std::ofstream(dir / "sub" / "a.txt") << "zwei drei";  // andere Groesse
    CHECK(w.poll());
    fs::last_write_time(dir / "sub" / "a.txt", fs::last_write_time(dir / "sub" / "a.txt") + std::chrono::seconds(5));
    CHECK(w.poll());   // nur Zeitstempel
    std::ofstream(dir / "b.txt") << "x";
    w.sync();          // eigenes Schreiben: nicht als Aenderung zaehlen
    CHECK(!w.poll());
    fs::remove(dir / "b.txt");
    CHECK(w.poll());   // geloescht
    fs::remove_all(dir);
}

TEST(gamepad_input_and_actions) {
    Input in;
    in.beginFrame();
    SDL_Event e{};
    e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    e.gaxis.axis = SDL_GAMEPAD_AXIS_LEFTX;
    e.gaxis.value = 32767;
    in.handleEvent(e);
    e.gaxis.axis = SDL_GAMEPAD_AXIS_LEFTY;
    e.gaxis.value = -2000;  // unter der Totzone
    in.handleEvent(e);
    e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    e.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    in.handleEvent(e);
    CHECK_NEAR(in.padAxis(SDL_GAMEPAD_AXIS_LEFTX), 1.0, 1e-4);
    CHECK(in.padAxis(SDL_GAMEPAD_AXIS_LEFTY) == 0.0f);
    CHECK(in.padDown(SDL_GAMEPAD_BUTTON_SOUTH) && in.padPressed(SDL_GAMEPAD_BUTTON_SOUTH));
    Actions a;
    a.bind("right", "D, Pad LeftX+");
    a.bind("left", "A, Pad LeftX-");
    a.bind("jump", "Space, Pad A");
    a.bind("kaputt", "Pad Quatsch");
    CHECK(a.down(in, "right") && !a.down(in, "left"));
    CHECK_NEAR(a.value(in, "right"), 1.0, 1e-4);
    CHECK(a.value(in, "left") == 0.0f);
    CHECK(a.down(in, "jump") && a.pressed(in, "jump"));
    CHECK(!a.down(in, "kaputt"));
    in.beginFrame();  // naechster Frame: pressed weg, down bleibt
    CHECK(a.down(in, "jump") && !a.pressed(in, "jump"));
    e.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
    in.handleEvent(e);
    CHECK(!a.down(in, "jump"));
}

TEST(console_commands_and_variables) {
    Console c;
    float speed = 6.0f;
    int n = 3;
    bool on = false;
    std::string name = "x";
    c.variable("speed", &speed);
    c.variable("n", &n);
    c.variable("on", &on);
    c.variable("name", &name);
    std::vector<std::string> got;
    c.command("spawn", "spawn <anzahl>", [&](const std::vector<std::string>& a) {
        got = a;
        return std::string("ok");
    });
    CHECK(c.execute("speed") == "speed = 6");
    CHECK(c.execute("speed 8.5") == "speed = 8.5" && speed == 8.5f);
    CHECK(c.execute("speed abc").find("keine Zahl") != std::string::npos && speed == 8.5f);
    CHECK(c.execute("n 7") == "n = 7" && n == 7);
    CHECK(c.execute("n 7.5").find("ganze Zahl") != std::string::npos);
    CHECK(c.execute("on an") == "on = an" && on);
    CHECK(c.execute("on 0") == "on = aus" && !on);
    CHECK(c.execute("on vielleicht").find("an/aus") != std::string::npos);
    CHECK(c.execute("name \"Max Mustermann\"") == "name = Max Mustermann" && name == "Max Mustermann");
    CHECK(c.execute("spawn 3 \"a b\" c") == "ok" && got.size() == 3 && got[1] == "a b");
    CHECK(c.execute("spwan").find("unbekannt") != std::string::npos);
    CHECK(c.execute("spaw").find("spawn") != std::string::npos);  // Vorschlag
    CHECK(c.execute("").empty() && c.execute("   ").empty());
    CHECK(c.execute("help spawn") == "spawn <anzahl>");
    CHECK(c.execute("help").find("speed") != std::string::npos);
    CHECK(Console::split("a  \"b c\"  \"\" d\\\"e").size() == 4);
    CHECK(c.complete("s").size() >= 2);
    // Ausnahme im Befehl wird abgefangen
    c.command("boom", "", [](const std::vector<std::string>&) -> std::string { throw std::runtime_error("kaputt"); });
    CHECK(c.execute("boom").find("kaputt") != std::string::npos);
    // Verlauf
    c.execute("n 1");
    c.historyStep(-1);
    CHECK(c.input == "n 1");
    c.historyStep(-1);
    CHECK(c.input == "boom");
    c.historyStep(1);
    c.historyStep(1);
    CHECK(c.input.empty());
    c.execute("clear");
    CHECK(c.lines().empty());
}

TEST(anim_state_machine) {
    const char* text =
        "[machine]\nstart = idle\nfade = 0.1\n"
        "[state idle]\nclip = idle\n[state run]\nclip = run\nspeed = 1.5\n[state attack]\nclip = slash\nloop = false\n"
        "[transition]\nfrom = attack\nto = idle\nwhen = finished\n"
        "[transition]\nfrom = idle, run\nto = attack\nwhen = hit\nfade = 0.05\n"
        "[transition]\nfrom = *\nto = run\nwhen = speed > 0.5\n"
        "[transition]\nfrom = run\nto = idle\nwhen = !moving\n";
    AnimStateMachine sm;
    std::string err;
    CHECK(sm.load(text, err));
    CHECK(sm.state() == "idle" && sm.clip() == "idle" && sm.loop());
    CHECK(!sm.update(false));                       // nichts gesetzt
    sm.set("speed", 1.0f);
    sm.set("moving", true);
    CHECK(sm.update(false) && sm.state() == "run" && sm.speed() == 1.5f && sm.fade() == 0.1f);
    CHECK(!sm.update(false));                       // run -> run gibt es nicht (keine Selbstuebergaenge)
    sm.trigger("hit");
    CHECK(sm.update(false) && sm.state() == "attack" && sm.clip() == "slash" && !sm.loop() && sm.fade() == 0.05f);
    sm.set("speed", 0.0f);
    CHECK(!sm.update(false) && sm.state() == "attack");  // Trigger verbraucht, Clip laeuft noch
    CHECK(sm.update(true) && sm.state() == "idle");      // Clip zu Ende -> idle
}

TEST(anim_state_machine_errors_and_order) {
    AnimStateMachine sm;
    std::string err;
    CHECK(!sm.load("", err));
    CHECK(!sm.load("[state a]\n[transition]\nto = b\nwhen = x\n", err) && err.find("to") != std::string::npos);
    CHECK(!sm.load("[state a]\n[transition]\nto = a\nwhen =\n", err));
    CHECK(!sm.load("[state a]\n[state a]\n", err));
    CHECK(!sm.load("[machine]\nstart = zz\n[state a]\n", err));
    // erste passende Transition gewinnt; finished loest nur bei clipFinished aus
    CHECK(sm.load("[state a]\n[state b]\n[state c]\n[transition]\nfrom = a\nto = b\nwhen = go\n[transition]\nfrom = a\nto = c\nwhen = go\n"
                  "[transition]\nfrom = b\nto = a\nwhen = finished\n", err));
    sm.set("go", true);
    CHECK(sm.update(false) && sm.state() == "b");
    CHECK(!sm.update(false));
    CHECK(sm.update(true) && sm.state() == "a");
    sm.reset();
    CHECK(sm.state() == "a");
}
