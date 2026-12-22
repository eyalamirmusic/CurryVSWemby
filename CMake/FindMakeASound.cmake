include(CPM)

CPMAddPackage(
        NAME MakeASound
        GITHUB_REPOSITORY eyalamirmusic/MakeASound
        GIT_TAG develop
        EXCLUDE_FROM_ALL YES
        OPTIONS
            "MAKEASOUND_BUILD_SPEECH OFF"
            "MAKEASOUND_BUILD_PLUGIN OFF"
            "MAKEASOUND_BUILD_HOSTING OFF")
