#include "Controller.hpp"

#include "Dedicated.hpp"
#include "Renderer.hpp"

#include "../../Controller/Engine/Bind.hpp"
#include "../../Controller/Engine/Hook.hpp"
#include "../../Controller/Engine/Key.hpp"
#include "../../Controller/Mapping/Platform.hpp"

namespace Components
{
  namespace
  {
    std::unique_ptr<::Controller::runtime> theRuntime;
  }

  Dvar::Var Controller::sv_allowAimAssist;

  float Controller::lowRumble = 0.0f;
  float Controller::highRumble = 0.0f;

  namespace
  {
    float submittedLowRumble = 0.0f;
    float submittedHighRumble = 0.0f;
    bool rumbleSubmitted = false;
  }

  ::Controller::runtime* Controller::Runtime()
  {
    return theRuntime.get();
  }

  bool Controller::IsControllerInUse()
  {
    return theRuntime != nullptr && theRuntime->keys().in_use();
  }

  void Controller::OnMouseMove(const int dx, const int dy)
  {
    ::Controller::engine::note_mouse_move(dx, dy);
  }

  const char* Controller::PlatformString(const char* key)
  {
    if (!IsControllerInUse())
    {
      return nullptr;
    }

    // The controller strings are English.
    //
    if (Game::SEH_GetCurrentLanguage() != 0)
    {
      return nullptr;
    }

    const auto family = ::Controller::engine::active_glyph_family();

    // The low ammo warning draws this one as it is, without filling in the
    // reload binding, so name the bound button here. With no pad key on
    // reload it stays the plain "Reload".
    //
    if (std::strcmp(key, "PLATFORM_RELOAD") == 0)
    {
      const auto button = ::Controller::engine::bind_bridge::reload_key(::Controller::engine::local_client);
      return button ? ::Controller::mapping::reload_string(*button, family) : nullptr;
    }

    return ::Controller::mapping::platform_string(key, family);
  }

  Game::Material* Controller::TextGlyphMaterial(const char* name, const Game::Material* base)
  {
    return ::Controller::engine::text_glyph_material(name, base);
  }

  void Controller::SubmitRumble()
  {
    if (theRuntime == nullptr)
      return;

    const auto& dvars = theRuntime->dvars();

    const auto enabled = ::Controller::engine::read(dvars.rumble, true);

    const auto scale = [](const float rumble, Game::dvar_t* dvar)
    {
      return std::clamp(rumble * std::clamp(::Controller::engine::read(dvar, 1.0f), 0.0f, 1.0f), 0.0f, 1.0f);
    };

    const auto low = enabled ? scale(lowRumble, dvars.rumble_scale_low) : 0.0f;
    const auto high = enabled ? scale(highRumble, dvars.rumble_scale_high) : 0.0f;

    if (rumbleSubmitted && low == submittedLowRumble && high == submittedHighRumble)
      return;

    if (!theRuntime->submit(::Controller::driver::rumble_request{low, high}))
      return;

    submittedLowRumble = low;
    submittedHighRumble = high;
    rumbleSubmitted = true;
  }

  void Controller::PlayHapticEffect(const ::Controller::haptic::effect& effect)
  {
    if (theRuntime == nullptr ||
      !::Controller::engine::read(theRuntime->dvars().rumble, true) ||
      !::Controller::engine::read(theRuntime->dvars().haptics, true))
      return;

    if (!theRuntime->supports_haptics())
      return;

    const auto intensity = std::clamp(
      ::Controller::engine::read(theRuntime->dvars().haptic_intensity, 1.0f), 0.0f, 1.0f);

    if (intensity <= 0.0f)
      return;

    auto scaled = effect;
    scaled.intensity *= intensity;

    theRuntime->submit(scaled);
  }

  void Controller::StopHapticEffect(const std::uint32_t tag)
  {
    if (theRuntime != nullptr)
      theRuntime->stop_haptic(tag);
  }

  void Controller::GPad_SetLowRumble(int, const double rumble)
  {
    lowRumble = static_cast<float>(std::clamp(rumble, 0.0, 1.0));
    SubmitRumble();
  }

  void Controller::GPad_SetHighRumble(int, const double rumble)
  {
    highRumble = static_cast<float>(std::clamp(rumble, 0.0, 1.0));
    SubmitRumble();
  }

  void Controller::GPad_StopRumbles(int)
  {
    lowRumble = 0.0f;
    highRumble = 0.0f;

    SubmitRumble();
  }

  void Controller::GPad_UpdateFeedbacks()
  {
    SubmitRumble();
  }

  Controller::Controller()
  {
    sv_allowAimAssist = Dvar::Register<bool>("sv_allowAimAssist", true, Game::DVAR_SYSTEMINFO,
      "Controls whether aim assist features on clients are enabled");

    if (Dedicated::IsEnabled())
    {
      ::Controller::engine::install_protocol();
      return;
    }

    if (theRuntime != nullptr)
      return;

#ifdef _DEBUG
    constexpr bool developer = true;
#else
    constexpr bool developer = false;
#endif

    theRuntime = std::make_unique<::Controller::runtime>(developer);
    ::Controller::engine::install(*theRuntime);

    Renderer::OnDeviceRecoveryBegin([]
    {
      ::Controller::engine::release_glyph_images();
    });
  }

  Controller::~Controller()
  {
  }
}
