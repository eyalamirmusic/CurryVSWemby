find_package(NanoTest REQUIRED)

# The governor is the app's own source: it needs the renderer's blocks, which
# the story does without.
nano_add_executable(CurryVSWembyTests
        SOURCES
            LookGovernorTests.cpp
            StoryTests.cpp
            "${PROJECT_SOURCE_DIR}/App/LookGovernor.cpp"
        TARGETS
            curry-vs-wemby-story
            eacp-models-blocks)

target_compile_definitions(CurryVSWembyTests PRIVATE
        CURRY_VS_WEMBY_ASSETS="${PROJECT_SOURCE_DIR}/Assets")
set_default_target_setting(CurryVSWembyTests)
