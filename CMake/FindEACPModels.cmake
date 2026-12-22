include(CPM)

CPMAddPackage(
        NAME EACPModels
        GITHUB_REPOSITORY eyalamirmusic/EACPModels
        GIT_TAG main
        EXCLUDE_FROM_ALL YES
        OPTIONS
            "EACP_MODELS_ENABLE_EXAMPLES OFF"
            "EACP_MODELS_ENABLE_TESTS OFF")
