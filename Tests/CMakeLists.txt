find_package(NanoTest REQUIRED)

# The look and its governor are the app's own sources: they need the renderer,
# which the story does without.
nano_add_executable(CurryVSWembyTests
        SOURCES
            FilmLookTests.cpp
            FrameMeterTests.cpp
            LookGovernorTests.cpp
            StoryTests.cpp
            WarmUpProgressTests.cpp
            "${PROJECT_SOURCE_DIR}/App/FilmLook.cpp"
            "${PROJECT_SOURCE_DIR}/App/FrameMeter.cpp"
            "${PROJECT_SOURCE_DIR}/App/LookGovernor.cpp"
            "${PROJECT_SOURCE_DIR}/App/WarmUpProgress.cpp"
        TARGETS
            curry-vs-wemby-story
            eacp-models-render)

target_compile_definitions(CurryVSWembyTests PRIVATE
        CURRY_VS_WEMBY_ASSETS="${PROJECT_SOURCE_DIR}/Assets")
set_default_target_setting(CurryVSWembyTests)
