#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <random>
#include <sstream>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

struct Input { int frame; bool down; bool p1; };

static std::vector<Input> g_macro;
static std::vector<Input> g_plan;
static size_t g_idx = 0;
static int g_attempts = 0;
static std::string g_info = "";
static std::mt19937 rng{std::random_device{}()};

static std::string getMode() {
    return Mod::get()->getSettingValue<std::string>("mode");
}

static std::string macroKey(PlayLayer* pl) {
    return fmt::format("macro_{}", pl->m_level->m_levelID.value());
}

static void saveMacro(PlayLayer* pl) {
    std::string s;
    for (auto& in : g_macro)
        s += fmt::format("{} {} {}\n", in.frame, (int)in.down, (int)in.p1);
    Mod::get()->setSavedValue<std::string>(macroKey(pl), s);
}

static void loadMacro(PlayLayer* pl) {
    g_macro.clear();
    auto s = Mod::get()->getSavedValue<std::string>(macroKey(pl));
    std::istringstream f(s);
    int fr, d, p;
    while (f >> fr >> d >> p) g_macro.push_back({fr, d != 0, p != 0});
}

static void buildPlan() {
    g_plan = g_macro;
    g_idx = 0;
    g_info = "";

    int n = 0;
    for (auto& in : g_macro) if (in.down) n++;
    if (n == 0) return;

    double P = Mod::get()->getSettingValue<double>("prob") / 100.0;
    double q = 1.0 - std::pow(P, 1.0 / n);

    int minF = (int)Mod::get()->getSettingValue<int64_t>("minf");
    int maxF = (int)Mod::get()->getSettingValue<int64_t>("maxf");
    if (maxF < minF) maxF = minF;

    std::uniform_real_distribution<double> u(0.0, 1.0);
    std::uniform_int_distribution<int> framesDist(minF, maxF);
    std::uniform_int_distribution<int> signDist(0, 1);

    int clickNum = 0;
    for (size_t i = 0; i < g_plan.size(); i++) {
        if (!g_plan[i].down) continue;
        clickNum++;
        if (u(rng) >= q) continue;

        int shift = framesDist(rng) * (signDist(rng) ? 1 : -1);
        g_plan[i].frame = std::max(1, g_plan[i].frame + shift);
        for (size_t j = i + 1; j < g_plan.size(); j++) {
            if (!g_plan[j].down && g_plan[j].p1 == g_plan[i].p1) {
                g_plan[j].frame = std::max(1, g_plan[j].frame + shift);
                break;
            }
        }
        g_info = fmt::format("Fallo en click {}/{} ({}{} frames)",
            clickNum, n, shift > 0 ? "+" : "", shift);
        break;
    }

    std::stable_sort(g_plan.begin(), g_plan.end(),
        [](const Input& a, const Input& b) { return a.frame < b.frame; });
}

class $modify(GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        if (PlayLayer::get() && button == 1) {
            auto mode = getMode();
            if (mode == "Record") {
                g_macro.push_back({static_cast<int>(m_gameState.m_currentProgress), down, isPlayer1});
            } else if (mode == "Play") {
                return;
            }
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (PlayLayer::get() && getMode() == "Play") {
            int f = static_cast<int>(m_gameState.m_currentProgress);
            while (g_idx < g_plan.size() && g_plan[g_idx].frame <= f) {
                auto& in = g_plan[g_idx++];
                GJBaseGameLayer::handleButton(in.down, 1, in.p1);
            }
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
};

class $modify(PlayLayer) {
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        g_attempts = 0;
        auto mode = getMode();
        if (mode == "Record") g_macro.clear();
        if (mode == "Play") loadMacro(this);
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        auto mode = getMode();

        if (mode == "Record") {
            int f = static_cast<int>(m_gameState.m_currentProgress);
            g_macro.erase(std::remove_if(g_macro.begin(), g_macro.end(),
                [f](const Input& in) { return in.frame > f; }), g_macro.end());
        }

        if (mode == "Play") {
            g_attempts++;
            buildPlan();
            log::info("Intento {} - {}", g_attempts, g_info);
        }
    }

    void levelComplete() {
        if (getMode() == "Record") saveMacro(this);
        if (getMode() == "Play")
            log::info("COMPLETADO en {} intentos", g_attempts);
        PlayLayer::levelComplete();
    }

    void onQuit() {
        if (getMode() == "Record") saveMacro(this);
        PlayLayer::onQuit();
    }
};
