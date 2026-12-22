#include "SceneView.h"

#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Format.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace CurryVSWemby
{
namespace
{
constexpr auto exposureStep = 0.5f;
constexpr auto orbitSensitivity = 0.5f;

// More of the story than this between two frames is a jump, not playback.
constexpr auto longestFrameGap = 0.25f;

// A frame later than this is a stall, not playback: the story waits for it.
constexpr auto longestStep = 0.1f;

// Going back within this long of a beat's start goes to the beat before it.
constexpr auto beatGrace = 0.6f;

#ifdef __EMSCRIPTEN__
// The most pixels a page draws: a browser on a dense display asks for several
// times these, which the film effects would all pay for.
constexpr auto mostWebPixels = 1920.f * 1080.f;

// The share of each side's pixels to draw, for the browser to stretch.
float webRenderScale(const Graphics::Rect& bounds, float pixelsPerPoint)
{
    auto pixels = bounds.w * bounds.h * pixelsPerPoint * pixelsPerPoint;
    return pixels > mostWebPixels ? std::sqrt(mostWebPixels / pixels) : 1.f;
}
#endif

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
    , director(makeShots(), story.duration, impactsIn(story.cues))
{
    setSampleCount(1);

    navigation.sensitivity = orbitSensitivity;
    navigation.room = arena();

    renderer.setEnvironment(
        EnvironmentLighting::fromHdr(EACPModels::makeNeutralEnvironment()));

    ballNode = EACPModels::findNode(model, "Ball");

    for (const auto* name: {"Steph_Torso", "Wemby_Torso"})
        if (auto node = EACPModels::findNode(model, name); node >= 0)
            playerNodes.add(node);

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

EACPModels::Vec3 SceneView::positionOf(int node) const
{
    return transformPoint(scene.getEvaluatedPose().worldMatrixOf(node), Vec3 {});
}

EACPModels::SceneCamera SceneView::currentCamera() const
{
    return directed ? director.cameraAt(time(), positionOf(ballNode))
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

void SceneView::focusOnPlayers(const EACPModels::SceneCamera& camera,
                               int pictureHeight)
{
    auto players = EACPModels::Vector<Vec3> {};

    for (auto node: playerNodes)
        players.add(positionOf(node));

    focusOnSubjects(options.depthOfField, camera, players, pictureHeight);
}

int SceneView::currentShot() const
{
    return directed ? director.shotAt(time()) : orbitShot;
}

bool SceneView::startsAfresh() const
{
    auto step = time() - drawnTime;
    return currentShot() != drawnShot || step < 0.f || step > longestFrameGap;
}

// The traced light, the antialiasing and the motion blur build on the frames
// before, which a cut or a jump leaves showing something else.
void SceneView::followLastFrame(int pictureHeight)
{
    if (startsAfresh())
        renderer.resetTemporalHistory();

    openShutter(options.motionBlur, shutter, time() - drawnTime, pictureHeight);
    drawnShot = currentShot();
    drawnTime = time();
}

const LookChoices& SceneView::getLookChoices() const
{
    return lookChoices;
}

void SceneView::setLook(const LookChoices& choices, int steps)
{
    auto exposure = options.exposure;
    lookChoices = choices;
    stepsDown = steps;
    options = makeFilmLook(quality, lookChoices, stepsDown);
    options.exposure = exposure;
}

void SceneView::render(GPU::Frame& frame)
{
    auto size = frame.pixelSize();
    auto height = static_cast<int>(size.y);
    auto camera = currentCamera();

    followLastFrame(height);
    fitLookToPicture(
        options, quality, lookChoices, stepsDown, static_cast<int>(size.x), height);
    focusOnPlayers(camera, height);
    renderer.render(
        frame, scene.getGpuModel(), camera, options, scene.deformation());
    drawnPicture = {static_cast<int>(size.x), height};
    drawnScale = options.renderScale;
}

std::string SceneView::describeDrawnSize() const
{
    if (drawnPicture == EACPModels::Blocks::UpscaleSize {})
        return {};

    auto drawn = EACPModels::Blocks::getUpscaleInputSize(drawnPicture, drawnScale);
    return Strings::format("{}x{} ({}%)",
                           drawn.width,
                           drawn.height,
                           static_cast<int>(std::lround(drawnScale * 100.f)));
}

PlayerView::PlayerView()
    : SceneView(sceneOrPlaceholder())
    , clock(story.duration)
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

    settings.onChoose = [this](const LookChoices& choices)
    { setLookChoices(choices); };
    showSettings();
}

void PlayerView::setLookChoices(const LookChoices& choices)
{
    if (choices == getLookChoices())
        return;

    governor.setEnabled(choices.quality == LookQuality::Auto);
    setLook(choices, governor.stepsDown());
    showSettings();
    repaint();
}

void PlayerView::showSettings()
{
    auto rate = meter.framesPerSecond();
    settings.show(
        {.choices = getLookChoices(),
         .reflections = options.rtReflections,
         .drawnSize = describeDrawnSize(),
         .frameRate = rate > 0 ? Strings::format("{} fps", rate) : std::string {}});
}

void PlayerView::update(Threads::FrameTime frameTime)
{
    if (std::exchange(settingsAreStale, false))
        showSettings();

    if (!scene.hasAnimations() || !scene.getPlayer().isPlaying())
        return;

    clock.advance(std::min(static_cast<float>(frameTime.delta), longestStep));
    showTime(clock.clipTime());
    sounds.setCrowdMoment(time());
    sounds.play(cues.advanceTo(time()));
    updateTitle();
}

void PlayerView::render(GPU::Frame& frame)
{
    keepUp();
    SceneView::render(frame);
}

void PlayerView::resized()
{
#ifdef __EMSCRIPTEN__
    // The display's scale is the page's own. The view's backingScale() has the
    // render scale in it already, and is not known before its first frame.
    setRenderScale(
        webRenderScale(getLocalBounds(), Graphics::primaryDisplay().backingScale));
#endif

    settings.layout();
}

#ifdef __EMSCRIPTEN__
void PlayerView::backingScaleChanged()
{
    resized();
}
#endif

// Times the frames that are drawn: a display link may tick between them.
void PlayerView::keepUp()
{
    auto now = Time::Instant::now();
    auto sinceLast = (now - std::exchange(lastFrame, now)).seconds();

    if (scene.getPlayer().isPlaying() && governor.addFrame(sinceLast))
        setLook(getLookChoices(), governor.stepsDown());

    // They are shown before the next frame: this one is open.
    settingsAreStale |= meter.addFrame(sinceLast);
}

void PlayerView::jumpTo(float seconds)
{
    clock.seekClip(seconds);
    showTime(seconds);

    // However short the jump, nothing moved through it.
    renderer.resetTemporalHistory();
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

void PlayerView::touchBegan(const Graphics::TouchEvent& event)
{
    settings.closeLists();
    SceneView::touchBegan(event);
}

void PlayerView::mouseDown(const Graphics::MouseEvent& event)
{
    settings.closeLists();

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
