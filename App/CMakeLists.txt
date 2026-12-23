# What the app is made of, apart from its window and its command line, so the
# tests link it too.
add_library(curry-vs-wemby-story STATIC
        CameraDirector.cpp
        Shots.cpp
        SoundBoard.cpp
        Story.cpp
        TimeWarp.cpp)

target_include_directories(curry-vs-wemby-story PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(curry-vs-wemby-story PUBLIC eacp-models MakeASound::MSampler)
set_default_target_setting(curry-vs-wemby-story)

eacp_add_app(CurryVSWemby
        FilmLook.cpp
        FrameMeter.cpp
        LookGovernor.cpp
        LookPreparation.cpp
        Main.cpp
        Offline.cpp
        PipelineWarmUp.cpp
        SceneView.cpp
        WarmUpPace.cpp
        WarmUpProgress.cpp
        BUNDLE_ID com.eyalamir.curryvswemby
        DISPLAY_NAME "Curry VS Wemby"
        DESCRIPTION "A brick-built one-on-one, won from half court."
        THREADS)

target_link_libraries(CurryVSWemby PRIVATE
        curry-vs-wemby-story
        eacp-models-render
        MakeASound::MSamplerPlayer)
set_target_properties(CurryVSWemby PROPERTIES MACOSX_BUNDLE TRUE)

# eacp has its UI module where it has text. Without it the settings keep their
# interface and draw nothing.
if (EACP_HAS_TEXT)
    target_sources(CurryVSWemby PRIVATE SettingsOverlay.cpp SettingsPanel.cpp)
    target_link_libraries(CurryVSWemby PRIVATE eacp-ui)
else ()
    target_sources(CurryVSWemby PRIVATE HiddenSettingsOverlay.cpp)
endif ()

# The scene and its sounds travel inside the app, read back by file name with
# EACPModels::bundledAssetBytes.
file(GLOB sounds CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/Assets/Sounds/*.wav")
eacp_models_bundle_assets(CurryVSWemby
        ALL_PLATFORMS
        FILES "${PROJECT_SOURCE_DIR}/Assets/BrickOneOnOne.glb" ${sounds})

eacp_set_gui_subsystem(CurryVSWemby)
set_default_target_setting(CurryVSWemby)

# The browser's audio thread shares the app's memory, so on the web the app is
# THREADS: files to serve together, on a cross-origin isolated page.
if (EMSCRIPTEN)
    # Shared memory is reserved up to its maximum, 2 GB by default, which phones
    # may refuse. The app uses up to about 300 MB, with reflections on, so it
    # starts with enough never to grow.
    target_link_options(CurryVSWemby PRIVATE
            -sINITIAL_MEMORY=320MB -sMAXIMUM_MEMORY=1GB)

    # eacp has no option for its page's look, so this directory's apps get its
    # template with Web/PageHead.html added. eacp reads the variable when this
    # directory is done; here it hides the cache entry of the same name.
    set(page_head "${CMAKE_CURRENT_SOURCE_DIR}/Web/PageHead.html")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${page_head}")
    file(READ "${EACP_WEB_PAGE_TEMPLATE}" page)
    file(READ "${page_head}" head)

    # PageHead.html loads eacp's script itself, once the page is isolated.
    set(page_script "<script src=\"eacp-app.js\"></script>")

    foreach (needed IN ITEMS "</head>" "${page_script}")
        string(FIND "${page}" "${needed}" found)

        if (found EQUAL -1)
            message(FATAL_ERROR "${EACP_WEB_PAGE_TEMPLATE} has no ${needed}, "
                    "which ${page_head} takes the place of")
        endif ()
    endforeach ()

    string(REPLACE "${page_script}" "" page "${page}")
    string(REPLACE "</head>" "${head}</head>" page "${page}")
    string(REPLACE "@EACP_WEB_PAGE_NAME@" "Curry VS Wemby" page "${page}")
    set(EACP_WEB_PAGE_TEMPLATE "${CMAKE_CURRENT_BINARY_DIR}/WebPage.html")
    file(WRITE "${EACP_WEB_PAGE_TEMPLATE}" "${page}")

    # A worker covers the folder it is served from, so it goes beside the page.
    file(GENERATE OUTPUT "$<TARGET_FILE_DIR:CurryVSWemby>/service-worker.js"
            INPUT "${CMAKE_CURRENT_SOURCE_DIR}/Web/ServiceWorker.js")
endif ()
