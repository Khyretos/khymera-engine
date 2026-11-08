#pragma once
// Rollback Fight (games/rollback_fight/README.md): a one-on-one fighting
// game played over the internet with rollback netcode (kke/net/RollbackLink.h,
// ENG-F55). The fight is Sim.h, plain integers; this module reads the
// controls, runs the fight offline or online, and draws it with boxes.
//
// Modes (the title's Play, or KKE_RBF=<mode> with KKE_MAIN_MENU=0):
//   bot       you against the sparring bot, on this machine
//   local     two players on one machine
//   lag       you against the bot through a simulated 100 ms each way connection,
//             both machines in this process: rollback you can feel without a second PC
//   host      host a match (port 27980 and up; with a relay, a join code too)
//   match     find a match on the relay's matchmaker
//   join      type an address or a join code (KKE_RBF=join:ADDRESS, watch:ADDRESS to spectate)

#include "Sim.h"

#include "kke/Module.h"
#include "kke/Rollback.h"
#include "kke/modules/ModelModule.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Texture.h> // Rml::Texture defined, not only forward-declared beside kke::Texture (clang-tidy forward-declaration-namespace)

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace Rml { class ElementDocument; class Event; }
namespace kke {
class InputModule;
namespace net { class RollbackOnline; class RollbackLink; class LoopbackNetwork; class LoopbackTransport; }
} // namespace kke

namespace rbf {

class RollbackFightModule : public kke::Module {
public:
    RollbackFightModule();
    ~RollbackFightModule() override;
    const char* name() const override { return "RollbackFight"; }
    std::vector<kke::ModuleDependency> dependencies() const override;
    void init(kke::Application& app) override;
    void fixedUpdate(const kke::FixedUpdateContext& ctx) override;
    void update(const kke::UpdateContext& ctx) override;
    uint64_t stateHash() const override;
    void shutdown() override;

    enum class Mode : uint8_t { None, Bot, Local, Lag, Host, Match, Join, Watch };
    void start(Mode mode, const std::string& address = {});
    void stop();

    struct Hud {
        std::string name[2], health[2] = { "0%", "0%" }, wins[2], clock, banner, sub, net, hint, address, relay;
        bool low[2] = { false, false };
        bool joining = false;
    };

private:
    void defineControls();
    void buildStage();
    void buildFighters();
    void buildHud();
    void updateHud();
    void draw(float dt);
    void placeCamera(float dt);
    uint8_t readInput(int player) const;
    kke::RollbackGame game(State& s);
    void tickOnline();
    void tickLag();
    void checkQuit();
    void onJoinClick(bool spectate);

    kke::Application* m_app = nullptr;
    kke::InputModule* m_input = nullptr;
    kke::ModelModule* m_models = nullptr;
    Mode m_mode = Mode::None;
    State m_state;                 // what is shown: offline the fight, online the newest (maybe guessed) frame
    State m_other;                 // lag mode: the bot's machine
    std::map<int32_t, uint64_t> m_hashAt; // checksum after each frame (re-runs overwrite): the quit check's
    std::unique_ptr<kke::net::RollbackOnline> m_online;
    std::unique_ptr<kke::net::LoopbackNetwork> m_loop;
    std::unique_ptr<kke::net::LoopbackTransport> m_loopA, m_loopB;
    std::unique_ptr<kke::net::RollbackLink> m_linkA, m_linkB;
    bool m_botSeat[2] = { false, true };
    bool m_botOnline = false;     // KKE_RBF_BOT: the local seat plays itself (tests)
    uint32_t m_botSalt = 1;
    int m_quitAt = -1;            // KKE_RBF_QUIT: frames, then log the checksum and quit
    int m_quitHold = -1;
    std::string m_relay, m_name;
    double m_now = 0;
    float m_lagMs = 100.0f;

    // drawing
    kke::ModelModule::ModelId m_cube = 0;
    struct Body { std::vector<kke::ModelModule::InstanceId> parts; };
    Body m_bodies[2];
    kke::ModelModule::InstanceId m_spark = 0;
    uint32_t m_sparkHits = 0;
    float m_sparkTime = 1.0f;
    glm::vec3 m_camMid{ 0.0f, 1.0f, 0.0f };
    float m_camDist = 6.0f;
    bool m_camInit = false;

    // HUD
    Hud m_hud;
    Rml::DataModelHandle m_hudModel;
    Rml::ElementDocument* m_hudDoc = nullptr;
};

} // namespace rbf
