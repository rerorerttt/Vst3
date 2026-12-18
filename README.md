# RouteTone VST3

Windows x64 VST3 guitar amp prototype built with JUCE 8.

The initial voicing is based on measurements of the supplied mono DI capture. It is a first-pass model, not a verified null-match against the processed reference recording. Build artifacts are produced by the GitHub Actions workflow.

Controls: Drive, Low, Presence, Width, Output.

Current implementation: mono DI input is processed through preamp saturation, low-frequency shaping, a midrange contour, cabinet low-pass filtering, and a short stereo decorrelation stage.
