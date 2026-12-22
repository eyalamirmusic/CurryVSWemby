#include "SceneView.h"

#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Format.h>

#include <algorithm>
#include <utility>

namespace CurryVSWemby
{
namespace
{
constexpr auto environmentIntensity = 0.55f;
constexpr auto bloomIntensity = 0.2f;
constexpr auto exposureStep = 0.5f;
constexpr auto orbitSensitivity = 0.5f;

// A frame later than this is a stall, not playback: the story waits for it.
constexpr auto longestStep = 0.1f;

// Going back within this long of a beat's start goes to the beat before it.
constexpr auto beatGrace = 0.6f;

// Inside build_scene.py's walls and above its floor.
EACPModels::Bounds arena()
{
    auto room = EACPModels::Bounds {};
    room.include(Vec3 {-12.8f, 0.15f, -16.f});
    room.include(Vec3 {12.8f, 14.f, 11.5f});
    return room;
}

EACPModels::Model sceneOrPlaceholder()
{
    auto result = importScene();

    if (result.model)
        return std::move(*result.model);

    Console::print(
        Strings::format("CurryVSWemby: the scene did not load: {}", result.error));
    return EACPModels::makeColouredCube();
}
} // namespace

EACPModels::ImportResult importScene()
{
    return EACPModels::importBundledGltf("BrickOneOnOne.glb");
}

std::optional<Span<const std::uint8_t>> bundledSound(const std::string& name)
{
    return EACPModels::bundledAssetBytes(name + ".wav");
}

SceneView::SceneView(EACPModels::Model model)
    : story(readStory(model.extras))
    , director(makeShots(), story.duration)
{
    setSampleCount(1);

    options.shadows.enabled = true;
    options.environmentIntensity = environmentIntensity;
    options.bloom.enabled = true;
    options.bloom.intensity = bloomIntensity;

    navigation.sensitivity = orbitSensitivity;
    navigation.room = arena();

    renderer.setEnvironment(
        EnvironmentLighting::fromHdr(EACPModels::makeNeutralEnvironment()));

    ballNode = EACPModels::findNode(model, "Ball");
    scene.setModel(std::move(model));

    if (scene.hasAnimations())
        scene.getPlayer().play(0);

    scene.refreshPose();
}

void SceneView::showTime(float seconds)
{
    scene.getPlayer().setTime(seconds);
    scene.refreshPose();
}

float SceneView::time() const
{
    return scene.hasAnimations() ? scene.getPlayer().getTime() : 0.f;
}

EACPModels::Vec3 SceneView::ballPosition() const
{
    return transformPoint(scene.getEvaluatedPose().worldMatrixOf(ballNode), Vec3 {});
}

EACPModels::SceneCamera SceneView::currentCamera() const
{
    return directed ? director.cameraAt(time(), ballPosition())
                    : orbit.sceneCamera();
}

void SceneView::takeOverCamera()
{
    if (!directed)
        return;

    orbit.lookAlong(currentCamera());
    keepWithinLimits(orbit, navigation);
    directed = false;
}

void SceneView::render(GPU::Frame& frame)
{
    renderer.render(
        frame, scene.getGpuModel(), currentCamera(), options, scene.deformation());
}

PlayerView::PlayerView()
    : SceneView(sceneOrPlaceholder())
    , cues(story.cues)
{
    setHandlesMouseEvents(true);
    setGrabsFocusOnMouseDown(true);

    for (const auto& name: sounds.loadAll(story))
        Console::print(Strings::format("CurryVSWemby: no sound \"{}\"", name));

    if (auto error = audio.start(); error != MakeASound::Error::NoError)
        Console::print(Strings::format("CurryVSWemby: playing without sound: {}",
                                       MakeASound::getErrorMessage(error)));

    sounds.startCrowd();
    setContinuous(scene.hasAnimations());
    updateTitle();
}

void PlayerView::update(Threads::FrameTime frameTime)
{
    if (!scene.hasAnimations() || !scene.getPlayer().isPlaying())
        return;

    scene.update(std::min(static_cast<float>(frameTime.delta), longestStep));
    sounds.play(cues.advanceTo(time()));
    updateTitle();
}

void PlayerView::jumpTo(float seconds)
{
    showTime(seconds);
    cues.seek(seconds);
    sounds.silence();
}

void PlayerView::stepBeat(int direction)
{
    if (story.beats.empty())
        return;

    auto last = story.beats.size() - 1;
    auto current = std::max(story.beatAt(time()), 0);
    auto justStarted = time() - story.beats[current].start < beatGrace;

    if (direction > 0)
        current = current == last ? 0 : current + 1;
    else if (justStarted)
        current = current == 0 ? last : current - 1;

    jumpTo(story.beats[current].start);
}

void PlayerView::togglePause()
{
    scene.getPlayer().togglePlaying();

    if (scene.getPlayer().isPlaying())
        sounds.resume();
    else
        sounds.pause();
}

void PlayerView::updateTitle()
{
    auto score = story.scoreAt(time());
    auto title = Strings::format("Curry VS Wemby - Steph {} : {} Wemby{}{}",
                                 score.steph,
                                 score.wemby,
                                 directed ? "" : " - orbit camera",
                                 sounds.isMuted() ? " - muted" : "");

    auto* window = getWindow();

    if (window == nullptr || title == shownTitle)
        return;

    window->setTitle(title);
    shownTitle = title;
}

void PlayerView::mouseDown(const Graphics::MouseEvent& event)
{
    if (isReframeClick(event))
        directed = true;

    updateTitle();
    repaint();
}

void PlayerView::mouseDragged(const Graphics::MouseEvent& event)
{
    takeOverCamera();
    dragOrbitCamera(orbit, event, getLocalBounds().h, navigation);
    updateTitle();
    repaint();
}

void PlayerView::mouseWheel(const Graphics::MouseEvent& event)
{
    takeOverCamera();
    wheelOrbitCamera(orbit, event, navigation);
    updateTitle();
    repaint();
}

void PlayerView::mouseMagnify(const Graphics::MouseEvent& event)
{
    takeOverCamera();
    magnifyOrbitCamera(orbit, event, navigation);
    updateTitle();
    repaint();
}

void PlayerView::keyDown(const Graphics::KeyEvent& event)
{
    using namespace Graphics::KeyCode;

    if (event.keyCode == Space && scene.hasAnimations())
        togglePause();
    else if (event.keyCode == RightArrow)
        stepBeat(1);
    else if (event.keyCode == LeftArrow)
        stepBeat(-1);
    else if (event.keyCode == R)
        jumpTo(0.f);
    else if (event.keyCode == M)
        sounds.setMuted(!sounds.isMuted());
    else if (event.keyCode == F && directed)
        takeOverCamera();
    else if (event.keyCode == F)
        directed = true;
    else if (event.keyCode == Equals)
        options.exposure = EACPModels::stepExposure(options.exposure, exposureStep);
    else if (event.keyCode == Minus)
        options.exposure = EACPModels::stepExposure(options.exposure, -exposureStep);
    else
        return passKeyOn();

    updateTitle();
    repaint();
}
} // namespace CurryVSWemby
