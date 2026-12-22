#pragma once

#include "CameraDirector.h"
#include "FilmLook.h"
#include "LookGovernor.h"
#include "SoundBoard.h"
#include "Story.h"
#include "TimeWarp.h"

#include <EACPModelsRender/EACPModelsRender.h>
#include <MakeASound/MSampler/Player.h>

#include <eacp/Core/Utils/Time.h>
#include <eacp/GPU/GPU.h>
#include <eacp/Graphics/Graphics.h>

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

    // Draws a look this many steps lighter than the quality's own.
    void lightenLook(int steps);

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

private:
    static constexpr auto orbitShot = -1;

    EACPModels::Vec3 positionOf(int node) const;
    void focusOnPlayers(const EACPModels::SceneCamera& camera, int pictureHeight);
    void followLastFrame(int pictureHeight);
    int currentShot() const;

    int stepsDown = 0;
    int ballNode = -1;
    EACPModels::Vector<int> playerNodes;

    // What the last frame showed.
    int drawnShot = orbitShot;
    float drawnTime = 0.f;
};

// Plays the scene with its sound, the winning shot in slow motion. Space pauses, the left and right arrows step
// between the story's beats, R starts over, F switches between the directed
// camera and an orbit camera (a drag also takes over), M mutes, = and - change
// the exposure. The look gets lighter where the device cannot keep up.
struct PlayerView final : SceneView
{
    PlayerView();

    void update(Threads::FrameTime time) override;
    void render(GPU::Frame& frame) override;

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

    LookGovernor governor {lightestLook(quality)};
    Time::Instant lastFrame = Time::Instant::now();
    PlaybackClock clock;
    CueTrack cues;
    MakeASound::MSampler::Player audio {soundBoardMixerOptions()};
    SoundBoard sounds {audio.getMixer(), bundledSound};
    std::string shownTitle;
};
} // namespace CurryVSWemby
