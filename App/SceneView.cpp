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

// The time between two frames of a display.
constexpr auto usualStep = 1.f / 60.f;

// The side of the shadow maps that nobody sees.
constexpr auto warmUpShadowMap = 256;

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

EnvironmentLighting arenaLight()
{
    return EnvironmentLighting::fromHdr(EACPModels::makeNeutralEnvironment());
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

    renderer.setEnvironment(arenaLight());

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

RenderOptions SceneView::fittedLook(const PickedLook& look,
                                    Graphics::Point size) const
{
    auto fitted = makeFilmLook(quality, look.choices, look.stepsDown);
    fitLookToPicture(fitted,
                     quality,
                     look.choices,
                     look.stepsDown,
                     static_cast<int>(size.x),
                     static_cast<int>(size.y));
    return fitted;
}

PreparableLook SceneView::preparable(const PickedLook& look) const
{
    auto size = Graphics::Point {static_cast<float>(drawnPicture.width),
                                 static_cast<float>(drawnPicture.height)};
    return {look, pipelinesOf(fittedLook(look, size))};
}

void SceneView::drawForWarmUp(Renderer& warmUpRenderer,
                              GPU::Frame& frame,
                              float moment,
                              RenderOptions look) const
{
    const auto& model = scene.getModel();
    auto player = scene.getPlayer();
    player.setTime(moment);
    auto pose = PoseDeformation {
        model, scene.hasAnimations() ? player.evaluate(model) : restPose(model)};
    auto ball = pose.getEvaluatedPose().worldMatrixOf(ballNode);
    auto camera = director.cameraAt(moment, transformPoint(ball, Vec3 {}));

    look.frustumCulling = false;
    look.shadows.cullCasters = false;
    look.shadows.directionalMapSize = warmUpShadowMap;
    look.shadows.spotMapSize = warmUpShadowMap;
    openShutter(look.motionBlur,
                shutter,
                usualStep,
                static_cast<int>(frame.pixelSize().y));
    warmUpRenderer.render(
        frame, scene.getGpuModel(), camera, look, pose.deformation());
}

EACPModels::Vector<float> SceneView::warmUpMoments() const
{
    auto moments = EACPModels::Vector<float> {};

    for (int i = 0; i < story.beats.size(); ++i)
    {
        auto isLast = i + 1 == story.beats.size();
        auto end = isLast ? story.duration : story.beats[i + 1].start;
        moments.add((story.beats[i].start + end) * 0.5f);
    }

    if (moments.empty())
        moments.add(0.f);

    return moments;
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

    isLoading = GPU::AsyncPipelines::isSupported();

    if (!isLoading)
        start();

    setContinuous(isLoading || scene.hasAnimations());
    updateTitle();

    settings.onChoose = [this](const LookChoices& choices)
    { setLookChoices(choices); };
    showSettings();
}

void PlayerView::setLookChoices(const LookChoices& choices)
{
    if (choices == picked)
        return;

    picked = choices;
    governor.setEnabled(picked.quality == LookQuality::Auto);
    pickLook();
    showSettings();
    repaint();
}

void PlayerView::pickLook()
{
    auto look = PickedLook {picked, governor.stepsDown()};
    auto waits = started && GPU::AsyncPipelines::isSupported();

    if (!waits || preparation.pick(preparable(look)))
        drawLook(look);
}

void PlayerView::drawLook(const PickedLook& look)
{
    setLook(look.choices, look.stepsDown);
    strain = LookGovernor {1};
}

void PlayerView::showSettings()
{
    auto rate = meter.framesPerSecond();
    auto look = makeFilmLook(quality, picked, governor.stepsDown());
    settings.show(
        {.choices = picked,
         .reflections = look.rtReflections,
         .drawnSize =
             preparation.isWaiting() ? "Preparing..." : describeDrawnSize(),
         .frameRate = rate > 0 ? Strings::format("{} fps", rate) : std::string {}});
}

void PlayerView::update(Threads::FrameTime frameTime)
{
    if (std::exchange(settingsAreStale, false))
        showSettings();

    if (isLoading)
        return;

    // The opening has been drawn by now, and stays for this frame.
    if (!started)
        return start();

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
    if (isLoading)
        warmUpPipelines(frame);

    if (isLoading)
        return;

    if (started)
    {
        keepUp();

        if (GPU::AsyncPipelines::isSupported())
            prepareLooks(frame);
    }

    SceneView::render(frame);
    reportLatePipelines();
}

void PlayerView::drawToPrepare(GPU::Frame& frame, const PreparableLook& look)
{
    if (warmUp == nullptr)
        warmUp = std::make_unique<PipelineWarmUp>(warmUpMoments(), arenaLight());
    else if (preparing != look.pipelines)
        warmUp->restart();

    preparing = look.pipelines;
    auto fitted = fittedLook(look.look, frame.pixelSize());
    warmUp->step(frame,
                 [&](Renderer& warmUpRenderer, GPU::Frame& target, float moment)
                 { drawForWarmUp(warmUpRenderer, target, moment, fitted); });
}

void PlayerView::warmUpPipelines(GPU::Frame& frame)
{
    auto look = PickedLook {getLookChoices(), governor.stepsDown()};
    drawToPrepare(
        frame, {look, pipelinesOf(fittedLook(look, frame.pixelSize()))});

    const auto& progress = warmUp->getProgress();
    auto percent = static_cast<int>(progress.share() * 100.f);

    if (std::exchange(shownPercent, percent) != percent)
        Console::print(
            Strings::format("CurryVSWemby: preparing shaders, {}%", percent));

    if (progress.state() == WarmUpProgress::State::Warming)
        return;

    auto stats = GPU::AsyncPipelines::stats(GPU::Device::shared());
    knownPipelines = stats.requested;

    if (stats.ready < stats.requested)
        Console::print(Strings::format("CurryVSWemby: starting without all shaders: "
                                       "{} never came, {} failed",
                                       stats.pending(),
                                       stats.failed));

    preparation.markReady(preparing);
    isLoading = false;
}

bool PlayerView::isBuildingPipelines() const
{
    return GPU::AsyncPipelines::stats(GPU::Device::shared()).pending() > 0;
}

// A phone has little memory for a second renderer and none of its battery to
// spare, so there a look is prepared when it is picked.
bool PlayerView::mayWorkAhead() const
{
    return !Graphics::primaryPointerIsTouch() && governor.stepsDown() == 0
           && strain.stepsDown() == 0;
}

void PlayerView::prepareLooks(GPU::Frame& frame)
{
    auto next = preparation.next(mayWorkAhead());

    if (!next)
    {
        warmUp = nullptr;
        return;
    }

    auto isUrgent = preparation.isWaiting();

    if ((!isUrgent && !strain.hasSettled())
        || !pace.isDue(isUrgent, isBuildingPipelines()))
        return;

    pace.stepDrawn();
    drawToPrepare(frame, *next);

    // What it asked for is not late.
    knownPipelines = GPU::AsyncPipelines::stats(GPU::Device::shared()).requested;

    if (warmUp->getProgress().state() == WarmUpProgress::State::Warming)
        return;

    preparation.markReady(preparing);

    // Gone before the look is drawn, which takes as much memory again.
    if (!preparation.next(mayWorkAhead()))
        warmUp = nullptr;

    if (!preparation.next(true))
        Console::print("CurryVSWemby: every look is prepared");
}

void PlayerView::start()
{
    started = true;
    lastFrame = Time::Instant::now();
    sounds.startCrowd();

    if (!GPU::AsyncPipelines::isSupported())
        return;

    auto looks = EACPModels::Vector<PreparableLook> {};

    for (const auto& look: looksWithinReach(quality))
        looks.add(preparable(look));

    preparation.prepareAhead(looks);

    // What the loading screen waits for.
    Console::print(Strings::format("CurryVSWemby: ready, {} pipelines in {:.1f} s",
                                   knownPipelines,
                                   (lastFrame - created).seconds()));
}

// Each is a hitch that the warm-up should have taken.
void PlayerView::reportLatePipelines()
{
    auto requested = GPU::AsyncPipelines::stats(GPU::Device::shared()).requested;
    auto late = requested - std::exchange(knownPipelines, requested);

    if (late > 0)
        Console::print(Strings::format(
            "CurryVSWemby: {} more pipelines at {:.1f} s", late, time()));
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

    pace.addFrame(sinceLast);

    // The settings are shown before the next frame: this one is open.
    settingsAreStale |= meter.addFrame(sinceLast);

    if (auto due = preparation.addFrame(sinceLast))
    {
        drawLook(*due);
        settingsAreStale = true;
    }

    // While a look waits, what is on screen is not what a step would lighten.
    auto isJudged = scene.getPlayer().isPlaying() && !preparation.isWaiting()
                    && !pace.wasDisturbed(isBuildingPipelines());

    if (!isJudged)
        return;

    strain.addFrame(sinceLast);

    if (governor.addFrame(sinceLast))
        pickLook();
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

    if (!started)
        return passKeyOn();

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
