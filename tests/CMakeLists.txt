# Tests link only fretview_core -- no JUCE, no plugin, no audio host. That is
# why core/ is a separate library: this binary builds and runs in seconds.

include(FetchContent)
FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.7.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(Catch2)

add_executable(fretview_tests
    TestMusic.cpp
    TestChords.cpp
    TestVoicings.cpp
)
target_link_libraries(fretview_tests PRIVATE fretview_core Catch2::Catch2WithMain)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(fretview_tests)
