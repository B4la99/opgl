#pragma once
// Zustandsautomat fuer Animationen (Idle -> Run -> Attack ...), ohne OpenGL. Nur Logik: sagt, welcher Clip laufen soll.
//
//   anim/hero.anim:
//     [state idle]   clip = idle
//     [state run]    clip = run       speed = 1.2
//     [state attack] clip = attack    loop = false
//     [transition]   from = idle, run   to = attack   when = attack        ; Trigger/Bool "attack"
//     [transition]   from = attack      to = idle     when = finished      ; Clip zu Ende
//     [transition]   from = *           to = run      when = speed > 0.1   ; Zahl vergleichen (> < >= <=)
//     [transition]   from = run         to = idle     when = !moving       ; "!" = Bool aus
//     fade = 0.2 (optional je Transition), start = idle in [machine]
//   Die erste passende Transition (Reihenfolge der Datei) gewinnt. "from = *" gilt in jedem Zustand.
//
//   Code:  AnimStateMachine sm; sm.load(text);  ... pro Frame:
//          sm.set("speed", v); if (hit) sm.trigger("attack");
//          sm.update(app.animFinished(file, id));
//          app.model(file, transform, sm.clip(), id);   // loop/fade siehe sm.loop(), sm.speed()

#include <map>
#include <string>
#include <vector>

class AnimStateMachine {
public:
    // false + error bei Syntaxfehlern oder unbekannten Zustaenden
    bool load(const std::string& text, std::string& error);

    void set(const std::string& name, float value) { values_[name] = value; }
    void set(const std::string& name, bool value) { values_[name] = value ? 1.0f : 0.0f; }
    void trigger(const std::string& name) { triggers_[name] = true; }  // gilt fuer ein update()

    // Prueft die Transitionen des aktuellen Zustands. clipFinished: nicht-loopender Clip ist zu Ende. true, wenn der Zustand wechselte.
    bool update(bool clipFinished);

    const std::string& state() const { return states_.empty() ? empty_ : states_[static_cast<size_t>(current_)].name; }
    const std::string& clip() const { return states_.empty() ? empty_ : states_[static_cast<size_t>(current_)].clip; }
    bool loop() const { return states_.empty() || states_[static_cast<size_t>(current_)].loop; }
    float speed() const { return states_.empty() ? 1.0f : states_[static_cast<size_t>(current_)].speed; }
    float fade() const { return fade_; }  // Ueberblendzeit der letzten Transition
    void reset();                          // zurueck in den Startzustand

private:
    struct State {
        std::string name, clip;
        bool loop = true;
        float speed = 1.0f;
    };
    enum class Op { Bool, NotBool, Greater, Less, GreaterEq, LessEq, Finished };
    struct Transition {
        std::vector<int> from;  // leer = jeder Zustand
        int to = 0;
        Op op = Op::Bool;
        std::string param;
        float value = 0.0f;
        float fade = 0.15f;
    };
    bool matches(const Transition& t, bool finished) const;

    std::vector<State> states_;
    std::vector<Transition> transitions_;
    std::map<std::string, float> values_;
    std::map<std::string, bool> triggers_;
    int start_ = 0, current_ = 0;
    float fade_ = 0.15f;
    std::string empty_;
};
