# iOS launcher startup

The first launcher window has no dependency on global resources or settings.
UIKit orientation preparation stays on the main thread. An owned QThread then
initializes the existing non-UI launcher directories, file logging, filesystem
and settings as their sole owner. No MainWindow or child consumer exists during
that phase. Completion transfers a typed `PreparedStartup` result before GUI
construction; the prepared constructor skips a second resource initialization.

The worker never calls widgets. Bootstrap and GUI-construction errors are shown
on the main thread. Closing the loading window marks cancellation before joining
the worker; a queued late completion cannot construct a window. Cancellation
waits for existing initialization rather than forcibly interrupting filesystem
or settings mutation. Closing the ready launcher does not start the game unless
`startGame` supplied explicit client arguments. Desktop and Android retain the
synchronous initialization path.

Validation must distinguish host Qt syntax/lifecycle checks from iOS first-frame
and watchdog acceptance. On an iOS debug build test a large mod tree, a missing
resource configuration, close-during-bootstrap, and normal launch to the game.
Confirm a visible responsive loading window, one filesystem/settings initializer,
no UI work on the worker and no game launch after cancellation. Host checks do
not prove UIKit visibility or device acceptance.
