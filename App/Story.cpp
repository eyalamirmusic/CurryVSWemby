#include "Story.h"

#include <limits>
#include <string_view>
#include <utility>

namespace CurryVSWemby
{
namespace
{
namespace Json = Miro::Json;

double numberIn(const Json::Object& object, std::string_view key, double fallback)
{
    const auto* value = Json::find(object, key);
    return value && value->isNumber() ? value->asNumber() : fallback;
}

float secondsIn(const Json::Object& object, std::string_view key)
{
    return static_cast<float>(numberIn(object, key, 0.0));
}

std::string textIn(const Json::Object& object, std::string_view key)
{
    const auto* value = Json::find(object, key);
    return value && value->isString() ? value->asString() : std::string {};
}

template <typename Read>
void forEachIn(const Json::Object& object, std::string_view key, Read read)
{
    const auto* list = Json::find(object, key);

    if (!list || !list->isArray())
        return;

    for (const auto& item: list->asArray())
        if (item.isObject())
            read(item.asObject());
}
} // namespace

int Story::beatAt(float time) const
{
    auto current = -1;

    for (int i = 0; i < beats.size() && beats[i].start <= time; ++i)
        current = i;

    return current;
}

ScoreChange Story::scoreAt(float time) const
{
    auto current = ScoreChange {};

    for (const auto& change: score)
        if (change.time <= time)
            current = change;

    return current;
}

Story readStory(const EACPModels::Extras& extras)
{
    auto story = Story {};
    const auto* json = extras.find("story");

    if (!json || !json->isObject())
        return story;

    const auto& source = json->asObject();
    story.duration = secondsIn(source, "seconds");

    forEachIn(
        source,
        "beats",
        [&](const Json::Object& beat)
        { story.beats.add(Beat {textIn(beat, "name"), secondsIn(beat, "start")}); });

    forEachIn(source,
              "score",
              [&](const Json::Object& change)
              {
                  story.score.add(ScoreChange {
                      secondsIn(change, "time"),
                      static_cast<int>(numberIn(change, "steph", 0.0)),
                      static_cast<int>(numberIn(change, "wemby", 0.0))});
              });

    forEachIn(source,
              "cues",
              [&](const Json::Object& cue)
              {
                  story.cues.add(
                      SoundCue {secondsIn(cue, "time"),
                                textIn(cue, "sound"),
                                static_cast<float>(numberIn(cue, "volume", 1.0))});
              });

    return story;
}

CueTrack::CueTrack(Vector<SoundCue> cuesToPlay)
    : cues(std::move(cuesToPlay))
{
}

void CueTrack::seek(float time)
{
    position = time;
    next = 0;

    while (next < cues.size() && cues[next].time < time)
        ++next;
}

Vector<SoundCue> CueTrack::advanceTo(float time)
{
    auto passed = Vector<SoundCue> {};

    if (time < position)
    {
        collectUpTo(std::numeric_limits<float>::max(), passed);
        next = 0;
    }

    collectUpTo(time, passed);
    position = time;
    return passed;
}

void CueTrack::collectUpTo(float time, Vector<SoundCue>& passed)
{
    for (; next < cues.size() && cues[next].time <= time; ++next)
        passed.add(cues[next]);
}
} // namespace CurryVSWemby
