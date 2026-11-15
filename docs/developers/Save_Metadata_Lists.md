# Save metadata lists

The current scenario list already reads lightweight JSON metadata, and loads the
full save header only for the selected entry. No second persistent index or
private save format is introduced.

A `ScenarioListBuilder` for saves captures a `SaveMetadata::ModVerificationContext`
once. Row and folder compatibility checks share that immutable snapshot, including
installed/active mods, gameplay-affecting parent mods and diagnostic names. A new
list request captures new state. Actual game loading uses the one-argument
`verifyMods`, which captures current state independently; a list result is not a
authorization to load under changed mods.

The context removes repeated mod-state construction from a list request. Tests
check matching, missing and excessive-mod diagnostics. This does not measure disk
scanning, parsing, server transport or end-to-end list latency.
