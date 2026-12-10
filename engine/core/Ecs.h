#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

// Kleines Entity-Component-System. Die Engine kennt keine Spielobjekte: Spiele definieren
// ihre eigenen Component-Structs und eigene "Systeme" (einfache Funktionen, die ueber
// World::each iterieren).
//
//   Entity e = world.create();
//   world.add<Transform>(e);
//   world.each<Transform>([](Entity e, Transform& t) { ... });

using Entity = uint32_t;
constexpr Entity kNullEntity = 0xFFFFFFFFu;

namespace ecs_detail {
inline size_t nextTypeId() {
    static size_t counter = 0;
    return counter++;
}
template <class T>
size_t typeId() {
    static const size_t id = nextTypeId();
    return id;
}

struct IPool {
    virtual ~IPool() = default;
    virtual void remove(Entity e) = 0;
};

template <class T>
struct Pool : IPool {
    std::vector<T> dense;
    std::vector<Entity> owners;     // dense[i] gehoert owners[i]
    std::vector<uint32_t> sparse;   // Entity -> Index in dense (oder kEmpty)
    static constexpr uint32_t kEmpty = 0xFFFFFFFFu;

    bool has(Entity e) const { return e < sparse.size() && sparse[e] != kEmpty; }

    T& add(Entity e, T value) {
        if (e >= sparse.size()) sparse.resize(static_cast<size_t>(e) + 1, kEmpty);
        if (sparse[e] != kEmpty) {
            dense[sparse[e]] = std::move(value);
            return dense[sparse[e]];
        }
        sparse[e] = static_cast<uint32_t>(dense.size());
        dense.push_back(std::move(value));
        owners.push_back(e);
        return dense.back();
    }

    void remove(Entity e) override {
        if (!has(e)) return;
        const uint32_t idx = sparse[e];
        const uint32_t last = static_cast<uint32_t>(dense.size() - 1);
        if (idx != last) {
            dense[idx] = std::move(dense[last]);
            owners[idx] = owners[last];
            sparse[owners[idx]] = idx;
        }
        dense.pop_back();
        owners.pop_back();
        sparse[e] = kEmpty;
    }
};
}  // namespace ecs_detail

class World {
public:
    Entity create() {
        if (!free_.empty()) {
            const Entity e = free_.back();
            free_.pop_back();
            alive_[e] = true;
            return e;
        }
        alive_.push_back(true);
        return static_cast<Entity>(alive_.size() - 1);
    }

    bool alive(Entity e) const { return e < alive_.size() && alive_[e]; }

    void destroy(Entity e) {
        if (!alive(e)) return;
        for (auto& pool : pools_)
            if (pool) pool->remove(e);
        alive_[e] = false;
        free_.push_back(e);
    }

    template <class T>
    T& add(Entity e, T value = T{}) {
        return pool<T>().add(e, std::move(value));
    }

    template <class T>
    bool has(Entity e) const {
        const auto* p = poolIfExists<T>();
        return p && p->has(e);
    }

    template <class T>
    T* get(Entity e) {
        auto* p = poolIfExists<T>();
        return p && p->has(e) ? &p->dense[p->sparse[e]] : nullptr;
    }

    template <class T>
    void remove(Entity e) {
        if (auto* p = poolIfExists<T>()) p->remove(e);
    }

    // Ruft f(Entity, T&) fuer jede Entity mit T auf. Waehrend der Iteration darf nichts
    // hinzugefuegt oder entfernt werden; zum Loeschen: erst einsammeln, danach destroy().
    template <class T, class F>
    void each(F&& f) {
        auto* p = poolIfExists<T>();
        if (!p) return;
        for (size_t i = 0; i < p->dense.size(); ++i) f(p->owners[i], p->dense[i]);
    }

    template <class A, class B, class F>
    void each(F&& f) {
        auto* pa = poolIfExists<A>();
        auto* pb = poolIfExists<B>();
        if (!pa || !pb) return;
        for (size_t i = 0; i < pa->dense.size(); ++i) {
            const Entity e = pa->owners[i];
            if (pb->has(e)) f(e, pa->dense[i], pb->dense[pb->sparse[e]]);
        }
    }

    template <class T>
    size_t count() const {
        const auto* p = poolIfExists<T>();
        return p ? p->dense.size() : 0;
    }

private:
    template <class T>
    ecs_detail::Pool<T>& pool() {
        const size_t id = ecs_detail::typeId<T>();
        if (id >= pools_.size()) pools_.resize(id + 1);
        if (!pools_[id]) pools_[id] = std::make_unique<ecs_detail::Pool<T>>();
        return *static_cast<ecs_detail::Pool<T>*>(pools_[id].get());
    }

    template <class T>
    ecs_detail::Pool<T>* poolIfExists() {
        const size_t id = ecs_detail::typeId<T>();
        return id < pools_.size() ? static_cast<ecs_detail::Pool<T>*>(pools_[id].get()) : nullptr;
    }
    template <class T>
    const ecs_detail::Pool<T>* poolIfExists() const {
        const size_t id = ecs_detail::typeId<T>();
        return id < pools_.size() ? static_cast<const ecs_detail::Pool<T>*>(pools_[id].get()) : nullptr;
    }

    std::vector<std::unique_ptr<ecs_detail::IPool>> pools_;
    std::vector<bool> alive_;
    std::vector<Entity> free_;
};
