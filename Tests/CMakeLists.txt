find_package(NanoTest REQUIRED)

nano_add_executable(CurryVSWembyTests
        SOURCES
            StoryTests.cpp
        TARGETS
            curry-vs-wemby-story)

target_compile_definitions(CurryVSWembyTests PRIVATE
        CURRY_VS_WEMBY_ASSETS="${PROJECT_SOURCE_DIR}/Assets")
set_default_target_setting(CurryVSWembyTests)
