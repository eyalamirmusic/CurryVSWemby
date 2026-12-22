# What the app is made of, apart from its window and its command line, so the
# tests link it too.
add_library(curry-vs-wemby-story STATIC
        CameraDirector.cpp
        Shots.cpp
        SoundBoard.cpp
        Story.cpp)

target_include_directories(curry-vs-wemby-story PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(curry-vs-wemby-story PUBLIC eacp-models MakeASound::MSampler)
set_default_target_setting(curry-vs-wemby-story)

eacp_add_app(CurryVSWemby
        Main.cpp
        Offline.cpp
        SceneView.cpp
        BUNDLE_ID com.eyalamir.curryvswemby
        DISPLAY_NAME "Curry VS Wemby"
        DESCRIPTION "A brick-built one-on-one, won from half court.")

target_link_libraries(CurryVSWemby PRIVATE
        curry-vs-wemby-story
        eacp-models-render
        MakeASound::MSamplerPlayer)
set_target_properties(CurryVSWemby PROPERTIES MACOSX_BUNDLE TRUE)

# The scene and its sounds travel inside the app, read back by file name with
# EACPModels::bundledAssetBytes.
file(GLOB sounds CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/Assets/Sounds/*.wav")
eacp_models_bundle_assets(CurryVSWemby
        ALL_PLATFORMS
        FILES "${PROJECT_SOURCE_DIR}/Assets/BrickOneOnOne.glb" ${sounds})

eacp_set_gui_subsystem(CurryVSWemby)
set_default_target_setting(CurryVSWemby)
