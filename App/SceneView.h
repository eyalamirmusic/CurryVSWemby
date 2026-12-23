#pragma once

#include "CameraDirector.h"
#include "FilmLook.h"
#include "FrameMeter.h"
#include "LookGovernor.h"
#include "LookPreparation.h"
#include "PipelineWarmUp.h"
#include "SettingsOverlay.h"
#include "SoundBoard.h"
#include "Story.h"
#include "TimeWarp.h"
#include "WarmUpPace.h"

#include <EACPModelsRender/EACPModelsRender.h>
#include <MakeASound/MSampler/Player.h>

#include <eacp/Core/Utils/Time.h>
#include <eacp/GPU/GPU.h>
#include <eacp/Graphics/Graphics.h>

#include <memory>
#include <string>

namespace CurryVSWemby
{
using namespace eacp;
using namespace EACPModels::Render;

// The scene and the sounds the app carries inside itself.
EACPModels::ImportResult importScene();
std::optional<Span<const std::uint8_t>> bundledSound(const std::string& name);

// The scene at any moment of its clip, seen by the director's camera or by an
// orbit camera the user moves. It makes no sound and plays nothing by itself.
struct SceneView : TouchNavigable<GPU::GPUView>
{
    explicit SceneView(EACPModels::Model model);

    // Clip time, as everything here is.
    void showTime(float seconds);
    float time() const;

    // Whether the moment to draw does not follow the one last drawn: the
    // camera cut, or the clip jumped.
    bool startsAfresh() const;

    void takeOverCamera();
    EACPModels::SceneCamera currentCamera() const;

    const LookChoices& getLookChoices() const;

    void render(GPU::Frame& frame) override;

    AnimatedModel scene;
    Story story;
    CameraDirector director;
    bool directed = true;
    OrbitCamera orbit;
    OrbitLimits navigation;
    DeviceQuality quality = qualityForThisDevice();
    RenderOptions options = makeFilmLook(quality);

    // The share of the time since the last frame that the shutter was open.
    float shutter = filmShutter;
    Renderer renderer;

protected:
    // Draws what is chosen, that many steps lighter while the quality is Auto.
    void setLook(const LookChoices& choices, int steps);

    // The size the last frame drew the scene at, as "1707x960 (67%)": the
    // scale is of the picture's own size.
    std::string describeDrawnSize() const;

    // A look as it is drawn in a picture of that size.
    RenderOptions fittedLook(const PickedLook& look, Graphics::Point size) const;

    // What it takes to draw a look at the size last drawn.
    PreparableLook preparable(const PickedLook& look) const;

    // Draws a moment, in clip time, as the view would in the look, with
    // nothing culled and the shutter open, and changes nothing here.
    void drawForWarmUp(Renderer& warmUpRenderer,
                       GPU::Frame& frame,
                       float moment,
                       RenderOptions look) const;

    // One in each beat, which between them show everything the story has.
    EACPModels::Vector<float> warmUpMoments() const;

private:
    static constexpr auto orbitShot = -1;

    EACPModels::Vec3 positionOf(int node) const;
    void focusOnPlayers(const EACPModels::SceneCamera& camera, int pictureHeight);
    void followLastFrame(int pictureHeight);
    int currentShot() const;

    LookChoices lookChoices;
    int stepsDown = 0;
    int ballNode = -1;
    EACPModels::Vector<int> playerNodes;

    // What the last frame showed.
    int drawnShot = orbitShot;
    float drawnTime = 0.f;
    float drawnScale = 1.f;
    EACPModels::Blocks::UpscaleSize drawnPicture;
};

// Plays the scene with its sound, the winning shot in slow motion. Space pauses, the left and right arrows step
// between the story's beats, R starts over, F switches between the directed
// camera and an orbit camera (a drag also takes over), M mutes, = and - change
// the exposure. The look gets lighter where the device cannot keep up, or is
// chosen in the settings.
//
// Where eacp builds pipelines in the background (the web), nothing plays and
// nothing but the settings is on screen until those of the look are there. Once
// the film has played smoothly for a while, those of the other looks are built
// between its frames, and one picked before its own are there waits for them.
struct PlayerView final : SceneView
{
    PlayerView();

    // Changes how the film is drawn and nothing else: it plays on.
    void setLookChoices(const LookChoices& choices);

    void update(Threads::FrameTime time) override;
    void render(GPU::Frame& frame) override;

    void resized() override;

#ifdef __EMSCRIPTEN__
    void backingScaleChanged() override;
#endif

    void touchBegan(const Graphics::TouchEvent& event) override;
    void mouseDown(const Graphics::MouseEvent& event) override;
    void mouseDragged(const Graphics::MouseEvent& event) override;
    void mouseWheel(const Graphics::MouseEvent& event) override;
    void mouseMagnify(const Graphics::MouseEvent& event) override;
    void keyDown(const Graphics::KeyEvent& event) override;

private:
    void jumpTo(float seconds);
    void stepBeat(int direction);
    void togglePause();
    void updateTitle();
    void keepUp();
    void showSettings();

    // Draws the picked look, as many steps lighter as the governor says, once
    // its pipelines are there.
    void pickLook();
    void drawLook(const PickedLook& look);

    // Until start(), PageHead.html's loading screen covers the view.
    void warmUpPipelines(GPU::Frame& frame);
    void start();
    void reportLatePipelines();

    // After start(), a moment every few frames at the most.
    void prepareLooks(GPU::Frame& frame);
    void drawToPrepare(GPU::Frame& frame, const PreparableLook& look);
    bool mayWorkAhead() const;
    bool isBuildingPipelines() const;

    // What the settings show. The look drawn follows when it is ready.
    LookChoices picked;

    LookGovernor governor {lightestLook(quality)};

    // Judges the look on screen even where a player chose it, for whether
    // there is time to prepare others.
    LookGovernor strain {1};

    FrameMeter meter;
    bool settingsAreStale = false;
    Time::Instant lastFrame = Time::Instant::now();
    PlaybackClock clock;
    CueTrack cues;
    MakeASound::MSampler::Player audio {soundBoardMixerOptions()};
    SoundBoard sounds {audio.getMixer(), bundledSound};
    std::string shownTitle;

    // With its loading screen up, and then once it plays.
    bool isLoading = false;
    bool started = false;

    // Kept only while there is something to prepare: its renderer has targets
    // and shadow maps of its own.
    std::unique_ptr<PipelineWarmUp> warmUp;

    LookPreparation preparation;
    WarmUpPace pace;
    LookPipelines preparing;
    int shownPercent = -1;
    int knownPipelines = 0;
    Time::Instant created = Time::Instant::now();

    SettingsOverlay settings {*this, reflectionsAreAvailable(quality)};
};
} // namespace CurryVSWemby
