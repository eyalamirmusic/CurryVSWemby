#pragma once

#include "CameraDirector.h"
#include "SoundBoard.h"
#include "Story.h"

#include <EACPModelsRender/EACPModelsRender.h>
#include <MakeASound/MSampler/Player.h>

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

    void showTime(float seconds);
    float time() const;

    void takeOverCamera();
    EACPModels::SceneCamera currentCamera() const;

    void render(GPU::Frame& frame) override;

    AnimatedModel scene;
    Story story;
    CameraDirector director;
    bool directed = true;
    OrbitCamera orbit;
    OrbitLimits navigation;
    RenderOptions options;
    Renderer renderer;

private:
    EACPModels::Vec3 ballPosition() const;

    int ballNode = -1;
};

// Plays the scene with its sound. Space pauses, the left and right arrows step
// between the story's beats, R starts over, F switches between the directed
// camera and an orbit camera (a drag also takes over), M mutes, = and - change
// the exposure.
struct PlayerView final : SceneView
{
    PlayerView();

    void update(Threads::FrameTime time) override;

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

    CueTrack cues;
    MakeASound::MSampler::Player audio {soundBoardMixerOptions()};
    SoundBoard sounds {audio.getMixer(), bundledSound};
    std::string shownTitle;
};
} // namespace CurryVSWemby
