#include "MobileGyro.h"
#if defined(__ANDROID__) || defined(__IOS__) || defined(__TVOS__)
#include <SDL.h>
#ifdef __ANDROID__
#include <SDL_system.h>
#include <jni.h>
#endif
#include <algorithm>
#include <array>
#include <memory>
#include <ship/Context.h>
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/controller/controldevice/controller/mapping/sdl/SDLGyroMapping.h>
#include <libultraship/bridge.h>
#include "soh/cvar_prefixes.h"
#include "soh/ShipInit.hpp"
#include "soh/Enhancements/game-interactor/GameInteractor.h"

namespace MobileGyro {
static std::array<int, 4> selectedInstances{ -1, -1, -1, -1 };
static std::string Key(uint8_t port) {
    return std::string(CVAR_PREFIX_CONTROLLERS ".GyroMappings.P") + std::to_string(port);
}
static void Save() {
    Ship::Context::GetRawInstance()->GetConsoleVariables()->Save();
}
static std::string SourceKey(uint8_t port) {
#ifdef __ANDROID__
    return Key(port) + ".AndroidSource";
#else
    return Key(port) + ".AppleSource";
#endif
}
bool UsesController(uint8_t port) {
#ifdef __TVOS__
    constexpr int defaultSource = 1; // Apple TV reads motion from a controller.
#else
    constexpr int defaultSource = 0; // Handhelds use their built-in gyro.
#endif
    const auto selected = CVarGetString((Key(port) + ".SelectedController").c_str(), "");
    return CVarGetInteger(SourceKey(port).c_str(), selected[0] ? 1 : defaultSource) != 0;
}
#if defined(__IOS__) && !defined(__TVOS__)
static SDL_Sensor* BuiltinSensor() {
    static SDL_Sensor* sensor = nullptr;
    if (!sensor) {
        if (!(SDL_WasInit(SDL_INIT_SENSOR) & SDL_INIT_SENSOR) && SDL_InitSubSystem(SDL_INIT_SENSOR) != 0)
            return nullptr;
        for (int i = 0; i < SDL_NumSensors(); ++i) {
            if (SDL_SensorGetDeviceType(i) == SDL_SENSOR_GYRO) {
                sensor = SDL_SensorOpen(i);
                break;
            }
        }
    }
    return sensor;
}
#endif
bool BuiltinAvailable() {
#ifdef __ANDROID__
    return true;
#elif defined(__IOS__) && !defined(__TVOS__)
    return BuiltinSensor() != nullptr;
#else
    return false;
#endif
}
static bool BuiltinRaw(float data[3]) {
#if defined(__IOS__) && !defined(__TVOS__)
    auto* sensor = BuiltinSensor();
    if (!sensor || SDL_SensorGetData(sensor, data, 3) != 0)
        return false;
    const auto orientation = SDL_GetDisplayOrientation(0);
    const float x = data[0], y = data[1];
    if (orientation == SDL_ORIENTATION_LANDSCAPE) {
        data[0] = -y;
        data[1] = x;
    } else if (orientation == SDL_ORIENTATION_LANDSCAPE_FLIPPED) {
        data[0] = y;
        data[1] = -x;
    }
    return true;
#else
    return false;
#endif
}
static bool Bridge(const std::string& name, float* data) {
#ifdef __ANDROID__
    auto* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    auto activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (!env || !activity)
        return false;
    auto cls = env->GetObjectClass(activity);
    auto arg = env->NewStringUTF(name.c_str());
    auto method = env->GetMethodID(cls, data ? "getControllerGyro" : "hasControllerGyro",
                                   data ? "(Ljava/lang/String;)[F" : "(Ljava/lang/String;)Z");
    bool found = false;
    if (method && !env->ExceptionCheck()) {
        if (data) {
            auto values = static_cast<jfloatArray>(env->CallObjectMethod(activity, method, arg));
            if (!env->ExceptionCheck() && values && env->GetArrayLength(values) >= 3) {
                env->GetFloatArrayRegion(values, 0, 3, data);
                found = true;
            }
            if (values)
                env->DeleteLocalRef(values);
        } else {
            found = env->CallBooleanMethod(activity, method, arg);
        }
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        found = false;
    }
    env->DeleteLocalRef(arg);
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return found;
#else
    return false;
#endif
}
std::vector<Source> Sources() {
    std::vector<Source> result;
    auto manager = Ship::Context::GetRawInstance()->GetControlDeck()->GetConnectedPhysicalDeviceManager();
    for (const auto& [id, name] : manager->GetConnectedSDLGamepadNames()) {
        auto* pad = SDL_GameControllerFromInstanceID(id);
        if (!pad || (!SDL_GameControllerHasSensor(pad, SDL_SENSOR_GYRO) && !Bridge(name, nullptr)))
            continue;
        char guid[33]{};
        SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(SDL_GameControllerGetJoystick(pad)), guid, sizeof(guid));
        const char* serial = SDL_GameControllerGetSerial(pad);
        result.push_back({ id, std::string(guid) + ":" + name + ":" + (serial ? serial : ""), name });
    }
    std::sort(result.begin(), result.end(), [](const Source& a, const Source& b) {
        return a.name == b.name ? a.instance < b.instance : a.name < b.name;
    });
    return result;
}
static const Source* DefaultSource(uint8_t port, const std::vector<Source>& sources) {
    auto manager = Ship::Context::GetRawInstance()->GetControlDeck()->GetConnectedPhysicalDeviceManager();
    std::vector<int> assigned;
    int preferred = -1;
    for (const auto& [id, pad] : manager->GetConnectedSDLGamepadsForPort(port)) {
        assigned.push_back(id);
        if (SDL_GameControllerGetPlayerIndex(pad) == port && (preferred < 0 || id < preferred)) preferred = id;
    }
    return ResolveDefault(sources, assigned, preferred);
}
static bool Raw(uint8_t port, float data[3]) {
    const std::string key = CVarGetString((Key(port) + ".SelectedController").c_str(), "");
    const auto sources = Sources();
    const auto* selected = key.empty() ? DefaultSource(port, sources) :
        Resolve(sources, key, selectedInstances.at(port),
                CVarGetInteger((Key(port) + ".AmbiguousController").c_str(), 0));
    if (!selected) return false;
    auto* pad = SDL_GameControllerFromInstanceID(selected->instance);
    if (pad && SDL_GameControllerHasSensor(pad, SDL_SENSOR_GYRO) &&
        SDL_GameControllerSetSensorEnabled(pad, SDL_SENSOR_GYRO, SDL_TRUE) == 0 &&
        SDL_GameControllerGetSensorData(pad, SDL_SENSOR_GYRO, data, 3) == 0)
        return true;
    return Bridge(selected->name, data);
}
bool Enabled(uint8_t port) {
    auto gyro = Ship::Context::GetRawInstance()->GetControlDeck()->GetControllerByPort(port)->GetGyro();
    return CVarGetInteger((Key(port) + ".Enabled").c_str(), gyro->GetGyroMapping() != nullptr);
}
class Mapping final : public Ship::ControllerGyroMapping {
  public:
    Mapping(uint8_t port, std::shared_ptr<Ship::SDLGyroMapping> original)
        : Ship::ControllerInputMapping(Ship::PhysicalDeviceType::SDLGamepad), Ship::ControllerGyroMapping(
                                                                                  Ship::PhysicalDeviceType::SDLGamepad,
                                                                                  port, original->GetSensitivity()),
          original(std::move(original)) {
    }
    bool Read(float& pitch, float& yaw) {
        pitch = yaw = 0;
        if (!Enabled(mPortIndex))
            return false;
        const auto key = Key(mPortIndex);
        const bool controller = UsesController(mPortIndex);
#ifdef __ANDROID__
        if (!controller)
            return original->ReadAndroidGyro(pitch, yaw);
#endif
        float data[3]{};
        if (!(controller ? Raw(mPortIndex, data) : BuiltinRaw(data)))
            return false;
        const auto gain = key + (controller ? ".Controller" : ".Device");
        pitch = (data[0] - CVarGetFloat((gain + "NeutralPitch").c_str(), 0)) *
                std::clamp(CVarGetInteger((gain + "VerticalSensitivity").c_str(), 100), 0, 300) / 100.0f;
        yaw = (data[1] - CVarGetFloat((gain + "NeutralYaw").c_str(), 0)) *
              std::clamp(CVarGetInteger((gain + "HorizontalSensitivity").c_str(), controller ? 150 : 100), 0, 300) /
              100.0f;
        return true;
    }
    void UpdatePad(float& x, float& y) override {
        x = y = 0;
        if (!Ship::Context::GetRawInstance()->GetControlDeck()->GamepadGameInputBlocked())
            Read(x, y);
    }
    void SaveToConfig() override {
        original->SaveToConfig();
    }
    void EraseFromConfig() override {
        original->EraseFromConfig();
    }
    std::string GetGyroMappingId() override {
        return original->GetGyroMappingId();
    }
    std::string GetPhysicalDeviceName() override {
        return SelectedName(mPortIndex);
    }
    void Recalibrate() override {
        const auto key = Key(mPortIndex);
        const bool controller = UsesController(mPortIndex);
#ifdef __ANDROID__
        if (!controller) {
            original->Recalibrate();
            return;
        }
#endif
        float data[3]{};
        if (controller ? Raw(mPortIndex, data) : BuiltinRaw(data)) {
            const auto gain = key + (controller ? ".Controller" : ".Device");
            CVarSetFloat((gain + "NeutralPitch").c_str(), data[0]);
            CVarSetFloat((gain + "NeutralYaw").c_str(), data[1]);
            Save();
        }
    }

  private:
    std::shared_ptr<Ship::SDLGyroMapping> original;
};
void Ensure(uint8_t port) {
    auto deck = Ship::Context::GetRawInstance()->GetControlDeck();
    if (!deck || !deck->GetControllerByPort(port))
        return;
    auto gyro = deck->GetControllerByPort(port)->GetGyro();
    if (!gyro->GetGyroMapping() && Enabled(port)) {
        const auto sources = Sources();
        if ((UsesController(port) && DefaultSource(port, sources)) || (!UsesController(port) && BuiltinAvailable())) {
            auto initial = std::make_shared<Ship::SDLGyroMapping>(port, 1.0f, 0.0f, 0.0f, 0.0f);
            gyro->SetGyroMapping(initial);
            initial->SaveToConfig();
            gyro->SaveGyroMappingIdToConfig();
        }
    }
    auto original = std::dynamic_pointer_cast<Ship::SDLGyroMapping>(gyro->GetGyroMapping());
    if (original) {
#if defined(__IOS__) || defined(__TVOS__)
        const auto key = Key(port);
        const auto oldKey = std::string(CVAR_PREFIX_CONTROLLERS ".GyroMappings.") + original->GetGyroMappingId();
        // Preserve calibration without turning an automatic source into a fixed selection.
        CVarSetFloat((key + ".ControllerNeutralPitch").c_str(),
                     CVarGetFloat((key + ".ControllerNeutralPitch").c_str(), CVarGetFloat((oldKey + ".NeutralPitch").c_str(), 0)));
        CVarSetFloat((key + ".ControllerNeutralYaw").c_str(),
                     CVarGetFloat((key + ".ControllerNeutralYaw").c_str(), CVarGetFloat((oldKey + ".NeutralYaw").c_str(), 0)));
#endif
        gyro->SetGyroMapping(std::make_shared<Mapping>(port, original));
    }
}
void Enable(uint8_t port, bool enabled) {
    auto gyro = Ship::Context::GetRawInstance()->GetControlDeck()->GetControllerByPort(port)->GetGyro();
    CVarSetInteger((Key(port) + ".Enabled").c_str(), enabled);
    if (enabled && !gyro->GetGyroMapping()) {
        auto mapping = std::make_shared<Ship::SDLGyroMapping>(port, 1.0f, 0.0f, 0.0f, 0.0f);
        gyro->SetGyroMapping(mapping);
        mapping->SaveToConfig();
        gyro->SaveGyroMappingIdToConfig();
    }
    Ensure(port);
    Save();
}
std::string SelectedName(uint8_t port) {
    const auto key = Key(port);
    if (!UsesController(port))
        return BuiltinAvailable() ? "Built-in gyro" : "Built-in gyro (unavailable)";
    const std::string selected = CVarGetString((key + ".SelectedController").c_str(), "");
    const auto sources = Sources();
    if (selected.empty()) {
        const auto* source = DefaultSource(port, sources);
        return source ? "Default: " + source->name : "No gyro-capable default controller connected";
    }
    if (const auto* source = Resolve(sources, selected, selectedInstances.at(port),
                                     CVarGetInteger((key + ".AmbiguousController").c_str(), 0)))
        return source->name;
    return std::string(CVarGetString((key + ".SelectedControllerName").c_str(), "Controller")) + " (unavailable)";
}
bool NeedsControllerSelection(uint8_t port) {
    const auto sources = Sources();
    const auto key = Key(port);
    const std::string selected = CVarGetString((key + ".SelectedController").c_str(), "");
    return sources.size() > 1 ||
           (!selected.empty() && !Resolve(sources, selected, selectedInstances.at(port),
                                          CVarGetInteger((key + ".AmbiguousController").c_str(), 0)));
}
void SelectDefault(uint8_t port) {
    const auto key = Key(port);
    CVarSetInteger(SourceKey(port).c_str(), 1);
    CVarSetString((key + ".SelectedController").c_str(), "");
    CVarSetString((key + ".SelectedControllerName").c_str(), "");
    CVarSetInteger((key + ".AmbiguousController").c_str(), 0);
    selectedInstances.at(port) = -1;
    CVarSetFloat((key + ".ControllerNeutralPitch").c_str(), 0);
    CVarSetFloat((key + ".ControllerNeutralYaw").c_str(), 0);
    Save();
}
void Select(uint8_t port, const Source* source) {
    const auto key = Key(port);
    if (!source && !BuiltinAvailable())
        return;
    CVarSetInteger(SourceKey(port).c_str(), source ? 1 : 0);
    CVarSetString((key + ".SelectedController").c_str(), source ? source->key.c_str() : "");
    CVarSetString((key + ".SelectedControllerName").c_str(), source ? source->name.c_str() : "");
    selectedInstances.at(port) = source ? source->instance : -1;
    const auto sources = Sources();
    const bool ambiguous = source && std::count_if(sources.begin(), sources.end(),
                                                   [&](const Source& other) { return other.key == source->key; }) > 1;
    CVarSetInteger((key + ".AmbiguousController").c_str(), ambiguous);
    CVarSetFloat((key + ".ControllerNeutralPitch").c_str(), 0);
    CVarSetFloat((key + ".ControllerNeutralYaw").c_str(), 0);
    Save();
}
bool Read(uint8_t port, float& pitch, float& yaw) {
    Ensure(port);
    auto mapping = std::dynamic_pointer_cast<Mapping>(
        Ship::Context::GetRawInstance()->GetControlDeck()->GetControllerByPort(port)->GetGyro()->GetGyroMapping());
    pitch = yaw = 0;
    return mapping && mapping->Read(pitch, yaw);
}
static void Register() {
    for (uint8_t port = 0; port < 4; ++port)
        Ensure(port);
    COND_HOOK(OnGameFrameUpdate, true, [] {
        for (uint8_t port = 0; port < 4; ++port)
            Ensure(port);
    });
}
static RegisterShipInitFunc init(Register);
} // namespace MobileGyro
#endif
